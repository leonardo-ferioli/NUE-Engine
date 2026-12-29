// Volumes without their files. The SDK's start code and every program that formats a partition open it like a file: they read the superblock, write a new one with an empty table, and
// dismount it. Here the files are the host's, so of a partition only its superblock exists; a new one empties the folder. `Partition0` is the whole disk: its first sectors, where the
// start code notes whose the cache partitions are, are a small file.
#include "io/marks.hpp"
#include "io/requests.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint32_t kSuperblock = 4096;
struct Superblock { char Signature[4]; uint32_t SerialNumber, SectorsPerCluster, RootCluster; };

std::vector<uint8_t>& superblock_of(Kernel& k, Volume& v) {
    if (v.superblock.empty()) {
        const Superblock s{{'F', 'A', 'T', 'X'}, serial_number(k, v), kCluster / 512, 1};
        v.superblock.assign(kSuperblock, 0xFF);
        std::memcpy(v.superblock.data(), &s, sizeof(s));
    }
    return v.superblock;
}

nue_bool NUE_CALL collect(void* userdata, const nue_dir_entry* e) {
    static_cast<std::vector<std::pair<std::string, bool>>*>(userdata)->emplace_back(e->name, e->kind == NUE_ENTRY_DIRECTORY);
    return NUE_TRUE;
}
void empty(Kernel& k, const std::string& folder) {
    std::vector<std::pair<std::string, bool>> all;
    nue_vfs_list(folder.c_str(), collect, &all);
    for (const auto& [name, directory] : all) {
        const std::string path = folder + '/' + name;
        if (directory) empty(k, path);
        if (NUE_FAILED(nue_vfs_remove(path.c_str()))) k.bridge.log("xbox: a partition is formatted, and the host does not delete " + path);
    }
}

// The sectors in front of the partitions, in a file that is as long as what was written. Behind its end are zeros.
NtStatus note(Volume& v, uint64_t offset, uint8_t* to, const uint8_t* from, uint32_t bytes) {
    if (const size_t slash = v.folder.rfind('/'); from && slash != std::string::npos) nue_vfs_create_directory(v.folder.substr(0, slash).c_str());
    nue_file file = 0;
    const nue_result opened = nue_file_open(v.folder.c_str(), from ? NUE_OPEN_READ | NUE_OPEN_WRITE | NUE_OPEN_CREATE : NUE_OPEN_READ, &file);
    if (to) std::memset(to, 0, bytes);
    if (NUE_FAILED(opened)) return to && opened == NUE_ERR_NOT_FOUND ? kStatusSuccess : status_of(opened);
    size_t done = 0;
    const nue_result r = from ? nue_file_write_at(file, offset, from, bytes, &done) : nue_file_read_at(file, offset, to, bytes, &done);
    nue_file_close(file);
    return r == NUE_ERR_END_OF_DATA ? kStatusSuccess : status_of(r);
}
}  // namespace

uint32_t serial_number(Kernel&, Volume& v) {
    const uint32_t kept = v.kind == Volume::Kind::Fatx ? marks_of(v).serial : 0;
    return kept ? kept : 0x4E554500 + v.number;
}
bool recognized(Kernel& k, Volume& v) { return v.kind != Volume::Kind::Fatx || !std::memcmp(superblock_of(k, v).data(), "FATX", 4); }

NtStatus read_raw(Kernel& k, Volume& v, uint64_t offset, uint8_t* to, uint32_t bytes) {
    if (v.kind == Volume::Kind::Disc) {
        k.log_once("xbox: sectors of the disc are read from " + Kernel::hex(uint32_t(offset / v.sector)) + " on. There are only its files");
        return kStatusIoDeviceError;
    }
    if (offset + bytes > v.bytes) return kStatusEndOfFile;
    if (v.kind == Volume::Kind::Fatx) {
        const std::vector<uint8_t>& s = superblock_of(k, v);
        for (uint32_t n = 0; n < bytes; ++n) to[n] = offset + n < s.size() ? s[size_t(offset + n)] : 0;
        if (offset + bytes > s.size()) k.log_once("xbox: Partition" + std::to_string(v.number) + " is read behind its superblock: zeros");
        return kStatusSuccess;
    }
    Drives& drives = k.state<Drives>();
    for (uint32_t n = 1; n < kPartitions; ++n) {                    // a place inside a partition
        Volume& p = drives.partition(n);
        if (offset >= p.start && offset < p.start + p.bytes) return read_raw(k, p, offset - p.start, to, bytes);
    }
    return note(v, offset, to, nullptr, bytes);
}

NtStatus write_raw(Kernel& k, Volume& v, uint64_t offset, const uint8_t* from, uint32_t bytes) {
    if (v.kind == Volume::Kind::Disc) return kStatusMediaWriteProtected;
    if (offset + bytes > v.bytes) return kStatusDiskFull;
    if (v.kind == Volume::Kind::Raw) {
        Drives& drives = k.state<Drives>();
        for (uint32_t n = 1; n < kPartitions; ++n) {
            Volume& p = drives.partition(n);
            if (offset >= p.start && offset < p.start + p.bytes) return write_raw(k, p, offset - p.start, from, bytes);
        }
        return note(v, offset, nullptr, from, bytes);
    }
    std::vector<uint8_t>& s = superblock_of(k, v);
    if (offset < s.size()) {
        std::memcpy(s.data() + offset, from, std::min<size_t>(bytes, s.size() - size_t(offset)));
        v.formatted = recognized(k, v);
        if (v.formatted) {
            Superblock now;
            std::memcpy(&now, s.data(), sizeof(now));
            marks_of(v).serial = now.SerialNumber;
        }
    }
    if (offset + bytes > s.size()) k.log_once("xbox: Partition" + std::to_string(v.number) + " is written behind its superblock. A new file system is empty anyway; anything else is lost");
    return kStatusSuccess;
}

void dismount(Kernel& k, Volume& v) {
    ++v.dismounts;
    for (const auto& [path, open] : v.nodes) {
        const std::shared_ptr<Node> node = open.lock();
        if (!node) continue;
        settle(k, *node);
        if (node->file) nue_file_close(node->file);
        node->file = 0;
        node->deleted = true;                                       // its last handle has nothing left to do
    }
    v.nodes.clear();
    if (!v.formatted) return;
    v.formatted = false;
    empty(k, v.folder);
    marks_of(v).files.clear();
    save_marks(v);
    v.counted = false;
}

}  // namespace nue::legacy::xbox::system::io
