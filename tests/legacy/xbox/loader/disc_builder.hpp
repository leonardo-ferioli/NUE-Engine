// Writes a disc for the tests: the title's partition with the volume's descriptor, a tree of entries for each directory, and the files.
//
//   DiscBuilder d;
//   d.file("default.xbe", bytes);  d.file("media/intro.xmv", more);  d.folder("saves");
//   std::vector<uint8_t> image = d.build();
//   put32(&image[d.at("media/intro.xmv").entry + 8], 0x7FFFFFFF);          // a size that lies
#pragma once
#include "nue_legacy/xbox/loader/xdvdfs.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace xbox_test {

inline void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void put32(uint8_t* p, uint32_t v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }
inline std::vector<uint8_t> pattern(size_t bytes, uint32_t seed) {
    std::vector<uint8_t> v(bytes);
    for (uint8_t& b : v) { seed = seed * 1664525 + 1013904223; b = uint8_t(seed >> 24); }
    return v;
}

struct DiscBuilder {
    struct Node {
        std::string name;                                                   // in the console's bytes
        bool directory = false;
        std::vector<uint8_t> bytes;
        std::vector<Node> children;
        uint8_t attributes = 0x80;
        // ---- once it is built
        size_t entry = 0;                                                   // where its entry is in the image
        uint32_t sector = 0, size = 0;                                      // where it is itself
        uint32_t left = 0, right = 0;                                       // offsets in the table, in bytes; 0: none
    };
    Node root;
    uint64_t created = 126'000'000'000'000'000;                             // a day in 2000

    DiscBuilder() { root.directory = true; }
    Node& file(const std::string& path, std::vector<uint8_t> bytes) { Node& n = make(path); n.bytes = std::move(bytes); return n; }
    Node& folder(const std::string& path) { Node& n = make(path); n.directory = true; n.attributes = 0x10; return n; }
    Node& at(const std::string& path) { return make(path); }

    std::vector<uint8_t> build() {
        image_.assign(33 * kSector, 0);
        place(root);
        uint8_t* v = &image_[32 * kSector];
        std::memcpy(v, "MICROSOFT*XBOX*MEDIA", 20);
        put32(v + 0x14, root.sector);
        put32(v + 0x18, root.size);
        put32(v + 0x1C, uint32_t(created));
        put32(v + 0x20, uint32_t(created >> 32));
        std::memcpy(v + 0x7EC, "MICROSOFT*XBOX*MEDIA", 20);
        return image_;
    }

private:
    static constexpr uint32_t kSector = 2048;
    std::vector<uint8_t> image_;

    static std::string upper(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = char(c - 32); return s; }
    Node& make(const std::string& path) {
        Node* at = &root;
        for (size_t begin = 0; begin < path.size();) {
            const size_t end = std::min(path.find('/', begin), path.size());
            const std::string name = path.substr(begin, end - begin);
            begin = end + 1;
            const auto found = std::find_if(at->children.begin(), at->children.end(), [&](const Node& n) { return n.name == name; });
            if (found != at->children.end()) { at = &*found; continue; }
            Node n;
            n.name = name;
            n.directory = begin < path.size();
            if (n.directory) n.attributes = 0x10;
            at->children.push_back(std::move(n));
            at = &at->children.back();
        }
        return *at;
    }
    uint32_t sectors(size_t bytes) {
        const uint32_t first = uint32_t(image_.size() / kSector);
        image_.resize(image_.size() + (bytes + kSector - 1) / kSector * kSector);
        return first;
    }
    void place(Node& n) {
        if (!n.directory) {
            n.size = uint32_t(n.bytes.size());
            n.sector = n.bytes.empty() ? 0 : sectors(n.bytes.size());
            if (n.size) std::memcpy(&image_[size_t(n.sector) * kSector], n.bytes.data(), n.size);
            return;
        }
        std::sort(n.children.begin(), n.children.end(), [](const Node& a, const Node& b) { return upper(a.name) < upper(b.name); });
        uint32_t end = 0;
        tree(n.children, 0, n.children.size(), end);
        n.size = std::max((end + kSector - 1) / kSector, 1u) * kSector;
        n.sector = sectors(n.size);
        const size_t table = size_t(n.sector) * kSector;
        std::fill_n(image_.begin() + ptrdiff_t(table), n.size, uint8_t(0xFF));      // what no entry covers
        for (Node& c : n.children) {
            place(c);
            c.entry += table;
            uint8_t* e = &image_[c.entry];
            put16(e, c.left / 4);
            put16(e + 2, c.right / 4);
            put32(e + 4, c.sector);
            put32(e + 8, c.size);
            e[12] = c.attributes;
            e[13] = uint8_t(c.name.size());
            std::memcpy(e + 14, c.name.data(), c.name.size());
        }
    }
    // Gives the entries of a part of the names their places, the middle one first: it leads to the halves on both sides. An entry does not cross into another sector.
    static uint32_t tree(std::vector<Node>& children, size_t begin, size_t end, uint32_t& next) {
        if (begin == end) return 0;
        const size_t middle = (begin + end) / 2;
        Node& n = children[middle];
        const uint32_t bytes = uint32_t(14 + n.name.size() + 3) & ~3u;
        if (next / kSector != (next + bytes - 1) / kSector) next = (next / kSector + 1) * kSector;
        const uint32_t place = next;
        n.entry = place;
        next += bytes;
        n.left = tree(children, begin, middle, next);
        n.right = tree(children, middle + 1, end, next);
        return place;
    }
};

// An image in memory. The disc must never ask for what is not in it: `outside` counts when it does.
struct MemoryImage {
    std::vector<uint8_t> bytes;
    uint64_t begins = 0;                                                    // zeros before the bytes: a dump of a whole disc without writing 400 MB of it
    std::shared_ptr<unsigned> outside = std::make_shared<unsigned>(0);

    uint64_t size() const { return begins + bytes.size(); }
    nue::legacy::xbox::loader::ReadImage reader() const {                   // this image must stay where it is
        return [this](uint64_t offset, void* buffer, size_t count) {
            if (offset > size() || count > size() - offset) { ++*outside; return false; }
            uint8_t* to = static_cast<uint8_t*>(buffer);
            const size_t zeros = offset < begins ? size_t(std::min<uint64_t>(count, begins - offset)) : 0;
            std::memset(to, 0, zeros);
            if (count > zeros) std::memcpy(to + zeros, &bytes[size_t(offset + zeros - begins)], count - zeros);
            return true;
        };
    }
};

}  // namespace xbox_test
