#include "iso9660/volume.hpp"

#include "nue/core.h"
#include "nue_legacy/disc/disc.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <utility>

namespace nue::legacy::disc {
namespace {

constexpr uint32_t kDescriptor = 16, kPathTables = 18, kXaBytes = 14, kLongestRecord = 255;
constexpr uint64_t kMostSectors = 0xFFFFFFFFull - kLeadIn;

// Names are sorted by what is before the dot, then by what is behind it.
using Key = std::pair<std::string, std::string>;
Key key_of(const std::string& name) {
    std::string big = name;
    for (char& c : big) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    const size_t dot = big.rfind('.');
    if (dot == std::string::npos) return {big, {}};
    return {big.substr(0, dot), big.substr(dot + 1)};
}

struct Node {
    std::string name;                                              // of a file: with ;1
    std::map<Key, size_t> children;                                // places in the list of nodes
    size_t parent = 0;
    int64_t file = -1;                                             // which of the files; -1: a folder
    uint32_t sector = 0, bytes = 0;
    uint32_t number = 1;                                           // of a folder: its place in the path tables, from 1
    uint8_t date[7] = {100, 1, 1, 0, 0, 0, 0};
};

void little(uint8_t* p, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) p[i] = uint8_t(v >> 8 * i); }
void big(uint8_t* p, uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) p[i] = uint8_t(v >> 8 * (bytes - 1 - i)); }
void both32(uint8_t* p, uint32_t v) { little(p, v, 4); big(p + 4, v, 4); }
void both16(uint8_t* p, uint32_t v) { little(p, v, 2); big(p + 2, v, 2); }
void text(uint8_t* p, size_t room, const std::string& value) {
    std::memset(p, ' ', room);
    std::memcpy(p, value.data(), std::min(room, value.size()));
}

uint32_t record_bytes(size_t name) { return uint32_t(33 + name + (name % 2 == 0 ? 1 : 0)) + kXaBytes; }

uint32_t write_record(uint8_t* p, const char* name, size_t length, const Node& of) {
    const uint32_t bytes = record_bytes(length);
    const bool folder = of.file < 0;
    p[0] = uint8_t(bytes);
    both32(p + 2, of.sector);
    both32(p + 10, of.bytes);
    std::memcpy(p + 18, of.date, 7);
    p[25] = folder ? 2 : 0;
    both16(p + 28, 1);                                             // the first disc of its set
    p[32] = uint8_t(length);
    std::memcpy(p + 33, name, length);
    uint8_t* xa = p + bytes - kXaBytes;                            // group and user (0), attributes, "XA", file number (0)
    big(xa + 4, folder ? 0x8D55 : 0x0D55, 2);
    xa[6] = 'X';
    xa[7] = 'A';
    return bytes;
}

class Tree {
public:
    Tree() : nodes_(1) {}
    bool add(const VolumeFile& file, int64_t number);              // false when the path cannot be on a disc
    void place(std::vector<uint32_t>* first, const std::vector<VolumeFile>& files, Volume* out);
    void write(const std::string& name, Volume* out) const;
private:
    size_t folder(size_t in, const std::string& name, const uint8_t date[7]);                 // 0: a file has that name, or it is too long
    // Every child with the place of its record in the folder. Returns the folder's length.
    template <class F> uint32_t walk(const Node& folder, F&& each) const {
        uint32_t at = 2 * record_bytes(1);                         // itself and the one above
        for (const auto& [key, child] : folder.children) {
            const uint32_t bytes = record_bytes(nodes_[child].name.size());
            if (at % kDataBytes + bytes > kDataBytes) at = (at / kDataBytes + 1) * kDataBytes;                    // a record does not cross the end of a sector
            each(at, nodes_[child]);
            at += bytes;
        }
        return (at + kDataBytes - 1) / kDataBytes * kDataBytes;
    }
    std::vector<Node> nodes_;                                      // the root is the first
    std::vector<size_t> folders_;                                  // in the order of the path tables
    uint32_t path_bytes_ = 0, path_sectors_ = 0;
};

size_t Tree::folder(size_t in, const std::string& name, const uint8_t date[7]) {
    if (record_bytes(name.size()) > kLongestRecord) return 0;
    const Key key = key_of(name);
    if (const auto there = nodes_[in].children.find(key); there != nodes_[in].children.end()) return nodes_[there->second].file < 0 ? there->second : 0;
    Node node;
    node.name = name;
    node.parent = in;
    std::memcpy(node.date, date, 7);
    nodes_.push_back(std::move(node));
    nodes_[in].children[key] = nodes_.size() - 1;
    return nodes_.size() - 1;
}

bool Tree::add(const VolumeFile& file, int64_t number) {
    size_t in = 0;
    std::string name;
    for (size_t at = 0; at < file.path.size();) {
        const size_t end = std::min(file.path.find_first_of("/\\", at), file.path.size());
        name = file.path.substr(at, end - at);
        at = end + 1;
        if (end == file.path.size()) break;                        // the last part, with no slash behind it: the file
        if (!name.empty() && name != ".") {
            in = folder(in, name, file.date);
            if (in == 0) return false;
        }
        name.clear();
    }
    if (name.empty()) return in != 0;                              // a folder
    if (const size_t version = name.rfind(';'); version != std::string::npos && name.find_first_not_of("0123456789", version + 1) == std::string::npos) name.resize(version);
    if (name.empty() || record_bytes(name.size() + 2) > kLongestRecord) return false;
    const Key key = key_of(name);
    if (const auto there = nodes_[in].children.find(key); there != nodes_[in].children.end()) {
        Node& node = nodes_[there->second];
        if (node.file < 0) return false;                           // a folder has that name
        node.file = number;                                        // the later one counts
        std::memcpy(node.date, file.date, 7);
        return true;
    }
    Node node;
    node.name = name + ";1";
    node.parent = in;
    node.file = number;
    std::memcpy(node.date, file.date, 7);
    nodes_.push_back(std::move(node));
    nodes_[in].children[key] = nodes_.size() - 1;
    return true;
}

void Tree::place(std::vector<uint32_t>* first, const std::vector<VolumeFile>& files, Volume* out) {
    folders_.assign(1, 0);
    for (size_t i = 0; i < folders_.size(); ++i) {                 // it grows: level by level, those of one folder in the order of their names
        nodes_[folders_[i]].number = uint32_t(i + 1);
        for (const auto& [key, child] : nodes_[folders_[i]].children) if (nodes_[child].file < 0) folders_.push_back(child);
    }
    if (folders_.size() > 0xFFFF) nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "the disc has %zu folders, and its path tables can number 65535", folders_.size());
    path_bytes_ = 0;
    for (const size_t f : folders_) { const size_t length = f ? nodes_[f].name.size() : 1; path_bytes_ += uint32_t(8 + length + length % 2); }
    path_sectors_ = (path_bytes_ + kDataBytes - 1) / kDataBytes;
    uint64_t at = kPathTables + 4 * path_sectors_;
    for (const size_t f : folders_) {
        nodes_[f].sector = uint32_t(at);
        nodes_[f].bytes = walk(nodes_[f], [](uint32_t, const Node&) {});
        at += nodes_[f].bytes / kDataBytes;
    }
    out->head.assign(size_t(at) * kDataBytes, 0);
    std::vector<Node*> of_file(files.size(), nullptr);
    for (Node& node : nodes_) if (node.file >= 0) of_file[size_t(node.file)] = &node;
    for (size_t i = 0; i < files.size(); ++i) {
        if (!of_file[i]) continue;
        const uint64_t sectors = (uint64_t(files[i].size) + kDataBytes - 1) / kDataBytes;
        if (at + sectors > kMostSectors) {
            nue_log_write(NUE_LOG_ERROR, "disc", nullptr, 0, "%s has no room on a disc any more: it is an empty file there", files[i].path.c_str());
            of_file[i]->sector = uint32_t(at);
            continue;
        }
        of_file[i]->sector = (*first)[i] = uint32_t(at);
        of_file[i]->bytes = files[i].size;
        at += sectors;
    }
    out->sectors = uint32_t(at);
}

void Tree::write(const std::string& name, Volume* out) const {
    uint8_t* const image = out->head.data();
    const Node& root = nodes_[0];

    uint8_t* d = image + size_t(kDescriptor) * kDataBytes;
    d[0] = 1;                                                      // the primary one
    std::memcpy(d + 1, "CD001", 5);
    d[6] = 1;
    text(d + 8, 32, "");                                           // the system it is for
    text(d + 40, 32, name);
    both32(d + 80, out->sectors);
    both16(d + 120, 1);                                            // one disc, and it is the first
    both16(d + 124, 1);
    both16(d + 128, kDataBytes);
    both32(d + 132, path_bytes_);
    for (uint32_t i = 0; i < 2; ++i) {
        little(d + 140 + 4 * i, kPathTables + i * path_sectors_, 4);
        big(d + 148 + 4 * i, kPathTables + (2 + i) * path_sectors_, 4);
    }
    uint8_t record[kLongestRecord] = {};
    write_record(record, "\0", 1, root);
    std::memcpy(d + 156, record, 34);                              // here without the attributes
    d[156] = 34;
    text(d + 190, 4 * 128 + 3 * 37, "");                           // whose it is, and three names of files
    constexpr const char* kNoTime = "0000000000000000";
    for (uint32_t i = 0; i < 4; ++i) std::memcpy(d + 813 + 17 * i, i ? kNoTime : "2000010100000000", 16);       // made, changed, ends, begins
    d[881] = 1;
    std::memcpy(d + 1024, "CD-XA001", 8);
    d += kDataBytes;
    d[0] = 0xFF;
    std::memcpy(d + 1, "CD001", 5);
    d[6] = 1;

    for (uint32_t table = 0; table < 4; ++table) {
        uint8_t* p = image + size_t(kPathTables + table * path_sectors_) * kDataBytes;
        const auto put = table < 2 ? little : big;
        for (const size_t f : folders_) {
            const Node& node = nodes_[f];
            const size_t length = f ? node.name.size() : 1;        // the root's name is a zero
            p[0] = uint8_t(length);
            put(p + 2, node.sector, 4);
            put(p + 6, nodes_[node.parent].number, 2);
            if (f) std::memcpy(p + 8, node.name.data(), length);
            p += 8 + length + length % 2;
        }
    }

    for (const size_t f : folders_) {
        uint8_t* const p = image + size_t(nodes_[f].sector) * kDataBytes;
        const uint32_t next = write_record(p, "\0", 1, nodes_[f]);
        write_record(p + next, "\1", 1, nodes_[nodes_[f].parent]);
        walk(nodes_[f], [&](uint32_t at, const Node& child) { write_record(p + at, child.name.data(), child.name.size(), child); });
    }
}

}  // namespace

Volume make_volume(const std::string& name, const std::vector<VolumeFile>& files) {
    Volume volume;
    volume.first.assign(files.size(), 0);
    Tree tree;
    for (size_t i = 0; i < files.size(); ++i) {
        if (!tree.add(files[i], int64_t(i))) nue_log_write(NUE_LOG_WARN, "disc", nullptr, 0, "%s cannot be on a disc and is left out: its name is empty or too long, or a file has the name of a folder", files[i].path.c_str());
    }
    tree.place(&volume.first, files, &volume);
    tree.write(name, &volume);
    return volume;
}

}  // namespace nue::legacy::disc
