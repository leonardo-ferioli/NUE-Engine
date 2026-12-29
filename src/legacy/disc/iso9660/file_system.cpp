// Reads ISO 9660 (ECMA-119): the primary volume descriptor, folders, records with the attributes of CD-ROM XA. The path tables are not needed: folders say the same.
#include "nue_legacy/disc/iso9660.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <unordered_set>

namespace nue::legacy::disc {
namespace {

constexpr uint32_t kFirstDescriptor = 16, kLastDescriptor = 128;
constexpr uint32_t kMostDamaged = 8;                               // sectors with a damaged record, after which a folder is not looked at any further
constexpr uint8_t kPrimary = 1, kEndOfDescriptors = 255;
constexpr uint8_t kFolder = 2, kAssociated = 4, kGoesOn = 0x80;    // flags of a record

uint32_t little16(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8; }
uint32_t little32(const uint8_t* p) { return little16(p) | little16(p + 2) << 16; }
uint32_t big16(const uint8_t* p) { return uint32_t(p[0]) << 8 | p[1]; }
uint32_t big32(const uint8_t* p) { return big16(p) << 16 | big16(p + 2); }
uint32_t sectors_of(uint32_t bytes) { return bytes / kDataBytes + (bytes % kDataBytes != 0); }

// Numbers are there twice, with the low byte first and with the high byte first. The first form counts, as on the consoles whose processor reads it, unless it points off the disc and the second does not:
// tools have written one of the two wrong, and nobody noticed on the console that reads the other.
uint32_t sector_at(const uint8_t* p, uint32_t sectors) {
    const uint32_t first = little32(p), second = big32(p + 4);
    return first >= sectors && second < sectors ? second : first;
}
uint32_t bytes_at(const uint8_t* p, uint32_t sectors) {
    const uint32_t first = little32(p), second = big32(p + 4);
    return sectors_of(first) > sectors && sectors_of(second) <= sectors ? second : first;
}

char upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; }
bool same(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return upper(x) == upper(y); });
}

// "A.BIN;1" is a name and a version. Without digits behind it the semicolon belongs to the name.
std::string_view split_version(std::string_view name, uint32_t* version) {
    const size_t at = name.rfind(';');
    if (at == std::string_view::npos || at + 1 == name.size() || name.size() - at > 6 || name.find_first_not_of("0123456789", at + 1) != std::string_view::npos) return name;
    *version = 0;
    for (const char c : name.substr(at + 1)) *version = *version * 10 + uint32_t(c - '0');
    return name.substr(0, at);
}

// The standard wants a dot in every name of a file, so one without an extension may end with it.
std::string_view without_dot(std::string_view name) { return name.size() > 1 && name.back() == '.' ? name.substr(0, name.size() - 1) : name; }

// Which file of a folder a part of a path means. Several versions of a file stand in falling order, and the first is meant when the path does not say.
const File* look_up(const std::vector<File>& files, std::string_view part) {
    uint32_t version = 0;
    const std::string_view name = without_dot(split_version(part, &version));
    const File* associated = nullptr;
    for (const File& f : files) {
        if (!same(without_dot(f.name), name) || (version && !f.folder && f.version != version)) continue;
        if ((f.flags & kAssociated) == 0) return &f;
        if (!associated) associated = &f;
    }
    return associated;
}

enum class Record { file, itself, above, damaged };

// One record, of at most `room` bytes.
Record read_record(const uint8_t* r, uint32_t room, uint32_t disc_sectors, File* out) {
    const uint32_t length = r[0], name_length = r[32];
    if (length < 34 || length > room || name_length == 0 || 33 + name_length > length) return Record::damaged;
    *out = File();
    out->sector = sector_at(r + 2, disc_sectors) + r[1];           // an extended attribute record comes before the data
    out->size = bytes_at(r + 10, disc_sectors);
    std::memcpy(out->date, r + 18, 7);
    out->flags = r[25];
    out->folder = (r[25] & kFolder) != 0;
    out->unit = r[26];
    out->gap = r[27];
    const uint32_t more = 33 + name_length + (name_length % 2 == 0 ? 1 : 0);
    if (length >= more + 14 && r[more + 6] == 'X' && r[more + 7] == 'A') {
        out->xa_attributes = uint16_t(big16(r + more + 4));
        out->xa_file = r[more + 8];
    }
    if (name_length == 1 && r[33] <= 1) return r[33] == 0 ? Record::itself : Record::above;
    uint32_t version = 1;
    out->name = split_version(std::string_view(reinterpret_cast<const char*>(r + 33), name_length), &version);
    out->version = uint16_t(version);
    return Record::file;
}

// Files of 4 GiB and more are cut into pieces with a record each. `last` takes the piece in when it follows it on the disc and their sum has 32 bits.
bool join(File* last, const File& piece) {
    if (last->size % kDataBytes || last->unit || last->sector + sectors_of(last->size) != piece.sector || uint64_t(last->size) + piece.size > 0xFFFFFFFFu) return false;
    last->size += piece.size;
    return true;
}

}  // namespace

bool FileSystem::mount(Disc& disc, std::string* error) {
    *this = FileSystem();
    const auto fail = [&](const std::string& text) {
        *this = FileSystem();
        if (error) *error = text;
        return false;
    };
    uint8_t s[kDataBytes];
    for (uint32_t at = kFirstDescriptor;; ++at) {
        const bool there = disc.read_data(at, s) && std::memcmp(s + 1, "CD001", 5) == 0;
        if (!there && at == kFirstDescriptor) return fail("sector 16 is not a volume descriptor of ISO 9660");
        if (!there || s[0] == kEndOfDescriptors || at == kLastDescriptor) return fail("the disc has no primary volume descriptor of ISO 9660");
        if (s[0] == kPrimary) break;                               // others: boot records, other alphabets, partitions
    }
    if (little16(s + 128) != kDataBytes && big16(s + 130) != kDataBytes) return fail("a file system with blocks of " + std::to_string(little16(s + 128)) + " bytes; those of a console's disc have 2048");
    const uint32_t sectors = disc.sectors();
    File root;
    if (read_record(s + 156, 34, sectors, &root) != Record::itself || !root.folder) return fail("the record of the root folder is damaged");
    std::string volume(reinterpret_cast<const char*>(s + 40), 32);
    volume.resize(volume.find_last_not_of(std::string_view(" \0", 2)) + 1);
    const uint32_t said = little32(s + 80);
    if (uint64_t(said) > uint64_t(sectors) + kLeadIn)              // images often lack the two seconds behind the last file
        nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "the file system of %s says %u sectors and the disc has %u: the image may be cut off", volume.c_str(), unsigned(said), unsigned(sectors));
    disc_ = &disc;
    root_ = root;
    volume_ = std::move(volume);
    if (!files_of(root_)) return fail("the root folder cannot be read: the image is damaged or cut off");
    return true;
}

bool FileSystem::read_folder(const File& folder, std::vector<File>* out) const {
    out->clear();
    if (!disc_ || !folder.folder) return false;
    const uint32_t disc_sectors = disc_->sectors();
    uint32_t damaged = 0;
    bool any = false, open = false, lost = false;                  // `open`: more pieces of the last file follow; `lost`: one of them could not be joined
    for (uint32_t i = 0; i < sectors_of(folder.size); ++i) {
        uint8_t s[kDataBytes];
        if (!disc_->read_data(folder.sector + i, s)) {
            nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "sector %u of a folder of %u cannot be read: files are missing in it", unsigned(folder.sector + i), unsigned(sectors_of(folder.size)));
            return any;
        }
        for (uint32_t at = 0; at + 34 <= kDataBytes && s[at];) {   // a zero: no record more in this sector
            File file;
            const Record kind = read_record(s + at, kDataBytes - at, disc_sectors, &file);
            if (kind == Record::damaged) {
                nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "a record of the folder in sector %u is damaged: what follows it in that sector is left out", unsigned(folder.sector + i));
                if (++damaged == kMostDamaged) return any;
                break;
            }
            any = true;
            at += s[at];
            if (kind != Record::file) continue;
            const bool goes_on = (file.flags & kGoesOn) != 0;
            file.flags = uint8_t(file.flags & ~kGoesOn);
            if (open) {
                if (!lost && !join(&out->back(), file)) {
                    lost = true;
                    nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "%s lies on the disc in pieces, or has 4 GiB and more: only the first %u bytes are read", file.name.c_str(), unsigned(out->back().size));
                }
            } else {
                out->push_back(std::move(file));
                lost = false;
            }
            open = goes_on;
        }
    }
    return any;
}

const std::vector<File>* FileSystem::files_of(const File& folder) const {
    if (const auto there = folders_.find(folder.sector); there != folders_.end()) return &there->second;
    std::vector<File> files;
    if (!read_folder(folder, &files)) return nullptr;
    return &folders_.emplace(folder.sector, std::move(files)).first->second;
}

bool FileSystem::find(const std::string& path, File* out) const {
    if (!disc_) return false;
    std::vector<const File*> way{&root_};
    for (size_t at = 0; at < path.size();) {
        const size_t end = std::min(path.find_first_of("/\\", at), path.size());
        const std::string_view part = std::string_view(path).substr(at, end - at);
        at = end + 1;
        if (part.empty() || part == ".") continue;
        if (part == "..") {
            if (way.size() > 1) way.pop_back();
            continue;
        }
        const std::vector<File>* files = way.back()->folder ? files_of(*way.back()) : nullptr;
        const File* found = files ? look_up(*files, part) : nullptr;
        if (!found) return false;
        way.push_back(found);
    }
    if (out) *out = *way.back();
    return true;
}

bool FileSystem::list(const std::string& folder, std::vector<File>* out) const {
    out->clear();
    File file;
    if (!find(folder, &file) || !file.folder) return false;
    const std::vector<File>* files = files_of(file);
    if (files) *out = *files;
    return files != nullptr;
}

uint32_t FileSystem::read(const File& file, uint32_t offset, void* out, uint32_t bytes) const {
    if (!disc_ || offset >= file.size) return 0;
    bytes = std::min(bytes, file.size - offset);
    auto* const to = static_cast<uint8_t*>(out);
    uint32_t done = 0;
    while (done < bytes) {
        const uint32_t n = (offset + done) / kDataBytes, skip = (offset + done) % kDataBytes, part = std::min(kDataBytes - skip, bytes - done);
        const uint32_t sector = file.sector + (file.unit ? n / file.unit * (uint32_t(file.unit) + file.gap) + n % file.unit : n);
        if (part == kDataBytes) {
            if (!disc_->read_data(sector, to + done)) break;
        } else {
            uint8_t s[kDataBytes];
            if (!disc_->read_data(sector, s)) break;
            std::memcpy(to + done, s + skip, part);
        }
        done += part;
    }
    return done;
}

bool FileSystem::read_all(const std::string& path, std::vector<uint8_t>* out) const {
    out->clear();
    File file;
    if (!find(path, &file) || file.folder) return false;
    // A damaged record may say any size: no more room than the disc has behind the file's first sector.
    const uint32_t sectors = disc_->sectors(), behind = file.sector < sectors ? sectors - file.sector : 0;
    const uint32_t bytes = uint32_t(std::min<uint64_t>(file.size, uint64_t(behind) * kDataBytes));
    out->resize(bytes);
    const uint32_t got = read(file, 0, out->data(), bytes);
    out->resize(got);
    return got == file.size;
}

// Folder by folder, each of them once: in a damaged image a folder may hold itself.
void FileSystem::make_index() const {
    const uint32_t disc_sectors = disc_->sectors();
    std::unordered_set<uint32_t> seen{root_.sector};
    std::vector<std::pair<const File*, std::string>> folders{{&root_, {}}};                    // with the path that the names in it follow
    for (size_t i = 0; i < folders.size(); ++i) {
        const std::string path = folders[i].second;
        const std::vector<File>* files = files_of(*folders[i].first);
        if (!files) continue;
        for (const File& f : *files) {
            if (f.folder) {
                if (seen.insert(f.sector).second) folders.emplace_back(&f, path + f.name + "/");
                continue;
            }
            if (f.size == 0 || f.sector >= disc_sectors) continue;
            const uint32_t last = sectors_of(f.size) - 1;
            const uint64_t end = uint64_t(f.sector) + (f.unit ? last / f.unit * (uint64_t(f.unit) + f.gap) + last % f.unit : last) + 1;
            Extent e;
            e.first = f.sector;
            e.end = uint32_t(std::min<uint64_t>(end, disc_sectors));
            e.unit = f.unit;
            e.gap = f.gap;
            e.path = path + f.name;
            extents_.push_back(std::move(e));
        }
    }
    std::stable_sort(extents_.begin(), extents_.end(), [](const Extent& a, const Extent& b) { return a.first < b.first; });
    uint32_t reach = 0;
    for (Extent& e : extents_) e.reach = reach = std::max(reach, e.end);
    indexed_ = true;
}

bool FileSystem::at_sector(uint32_t sector, std::string* path) const {
    if (path) path->clear();
    if (!disc_) return false;
    if (!indexed_) make_index();
    // From the last file that begins at or before the sector backwards, as long as one further up can reach it. Files lie inside each other where they are interleaved.
    const Extent* found = nullptr;
    for (auto e = std::upper_bound(extents_.begin(), extents_.end(), sector, [](uint32_t wanted, const Extent& x) { return wanted < x.first; }); e != extents_.begin();) {
        --e;
        if (e->reach <= sector || (found && e->first != found->first)) break;
        if (sector < e->end && (!e->unit || (sector - e->first) % (uint32_t(e->unit) + e->gap) < e->unit)) found = &*e;          // of several names for the same sectors the first on the disc
    }
    if (found && path) *path = found->path;
    return found != nullptr;
}

}  // namespace nue::legacy::disc
