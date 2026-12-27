// Finds the title's partition in an image, reads its directories, and gives the files. What an entry looks like is in xdvdfs_table.hpp. The volume's descriptor is one
// sector, the 32nd of the partition:
//
//   000 "MICROSOFT*XBOX*MEDIA"   014 u32 sector and 018 u32 size of the root's table   01C u64 time   7EC the same 20 letters again
#include "nue_legacy/xbox/loader/xdvdfs.hpp"

#include "code_page.hpp"
#include "xdvdfs_table.hpp"

#include <algorithm>
#include <cstring>
#include <map>

namespace nue::legacy::xbox::loader {
namespace {
constexpr char kMagic[] = "MICROSOFT*XBOX*MEDIA";
constexpr size_t kMagicBytes = 20;
constexpr uint64_t kDescriptor = 32 * uint64_t(kDiscSector);
constexpr uint64_t kXbox360Partitions[] = {0x0FD90000, 0x02080000};
constexpr size_t kMostEntries = 1u << 19;                           // far more than a title has: damage that multiplies ends here

template <typename T> T get(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof(v)); return v; }
}  // namespace

struct DiscScan {
    Disc& d;
    std::string* error;
    std::map<uint32_t, bool> tables = {};                           // by sector, those read so far. True: there was something in it

    bool fail(const std::string& text) const { if (error) *error = "disc image: " + text; return false; }
    bool fail(size_t entry, const std::string& text) const {
        const std::string path = d.path(d.entries_[entry]);
        return fail((d.entries_[entry].directory() ? "the directory \"" : "\"") + path + "\" " + text);
    }
    bool inside(uint32_t sector, uint32_t size) const {
        const uint64_t at = d.partition_ + uint64_t(sector) * kDiscSector;
        return at <= d.size_ && size <= d.size_ - at;
    }

    enum class Found { No, Damaged, Yes };
    Found descriptor(uint64_t partition, uint8_t (&sector)[kDiscSector]) const {
        if (d.size_ < partition + kDescriptor + kDiscSector || !d.read_(partition + kDescriptor, sector, kDiscSector)) return Found::No;
        if (std::memcmp(sector, kMagic, kMagicBytes) != 0) return Found::No;
        return std::memcmp(sector + kDiscSector - kMagicBytes, kMagic, kMagicBytes) == 0 ? Found::Yes : Found::Damaged;
    }
    bool volume() {
        uint8_t sector[kDiscSector];
        for (const uint64_t partition : {uint64_t(0), kTitlePartition}) {
            const Found found = descriptor(partition, sector);
            if (found == Found::Damaged) return fail("the descriptor of its volume is damaged");
            if (found == Found::No) continue;
            d.partition_ = partition;
            d.created_ = get<uint64_t>(sector + 0x1C);
            d.entries_.front().sector = get<uint32_t>(sector + 0x14);
            d.entries_.front().size = get<uint32_t>(sector + 0x18);
            return true;
        }
        for (const uint64_t partition : kXbox360Partitions) if (descriptor(partition, sector) == Found::Yes) return fail("this is a disc of the Xbox 360");
        return fail("there is no volume of the Xbox in it");
    }

    // Puts what is in a directory behind all entries known so far.
    bool directory(size_t index) {
        const uint32_t sector = d.entries_[index].sector, size = d.entries_[index].size;
        if (size == 0) return true;
        if (const auto known = tables.find(sector); known != tables.end()) return !known->second || fail(index, "is another one as well: the tree goes in a circle");
        if (!inside(sector, size)) return fail(index, "is not in the image: the image is not whole, or damaged");
        std::vector<uint8_t> table(std::min(size, kLongestTable));
        if (!d.read_(d.partition_ + uint64_t(sector) * kDiscSector, table.data(), table.size())) return fail(index, "cannot be read");
        std::vector<TableEntry> found;
        std::string why;
        if (!read_table(table, found, why)) return fail(index, why);
        tables[sector] = !found.empty();
        if (found.size() > kMostEntries - d.entries_.size()) return fail("there are too many files in it");

        const size_t first = d.entries_.size();
        for (TableEntry& f : found) {
            DiscEntry e;
            e.name = to_utf8(f.name);
            e.key = folded(f.name);
            e.sector = f.sector;
            e.size = f.size;
            e.attributes = f.attributes;
            e.parent = uint32_t(index);
            d.entries_.push_back(std::move(e));
        }
        std::sort(d.entries_.begin() + ptrdiff_t(first), d.entries_.end(), [](const DiscEntry& a, const DiscEntry& b) { return a.key < b.key; });
        d.entries_[index].first = uint32_t(first);
        d.entries_[index].count = uint32_t(found.size());
        for (size_t n = first; n < d.entries_.size(); ++n) {
            const DiscEntry& e = d.entries_[n];
            if (n > first && e.key == d.entries_[n - 1].key) return fail(n, "is there twice");
            if (!e.directory() && e.size && !inside(e.sector, e.size)) return fail(n, "is not in the image: the image is not whole, or damaged");
        }
        return true;
    }
};

Disc::Disc() : entries_(1) { entries_.front().attributes = kDiscDirectory; }

bool Disc::open(ReadImage read, uint64_t size, Disc& out, std::string* error) {
    Disc d;
    d.read_ = std::move(read);
    d.size_ = size;
    DiscScan scan{d, error};
    if (!scan.volume()) return false;
    for (size_t n = 0; n < d.entries_.size(); ++n) if (d.entries_[n].directory() && !scan.directory(n)) return false;
    out = std::move(d);
    return true;
}

std::span<const DiscEntry> Disc::list(const DiscEntry& directory) const { return std::span<const DiscEntry>(entries_).subspan(directory.first, directory.count); }

const DiscEntry* Disc::find(std::string_view path) const {
    const DiscEntry* at = &root();
    while (!path.empty()) {
        const size_t end = path.find_first_of("/\\");
        const std::string_view segment = path.substr(0, end);
        path = end == path.npos ? std::string_view() : path.substr(end + 1);
        if (segment.empty()) continue;
        std::string name;
        if (!to_console(segment, name)) return nullptr;
        const std::string key = folded(name);
        const std::span<const DiscEntry> in = list(*at);
        const auto found = std::lower_bound(in.begin(), in.end(), key, [](const DiscEntry& e, const std::string& k) { return e.key < k; });
        if (found == in.end() || found->key != key) return nullptr;
        at = &*found;
    }
    return at;
}

std::string Disc::path(const DiscEntry& entry) const {
    std::string s;
    for (const DiscEntry* e = &entry; e != &root(); e = &entries_[e->parent]) s = s.empty() ? e->name : e->name + "/" + s;
    return s;
}

bool Disc::read(const DiscEntry& file, uint64_t offset, void* buffer, size_t bytes, size_t* got) const {
    size_t n = 0;
    if (!file.directory() && offset < file.size) n = size_t(std::min<uint64_t>(bytes, file.size - offset));
    const bool ok = n == 0 || read_(partition_ + uint64_t(file.sector) * kDiscSector + offset, buffer, n);
    if (got) *got = ok ? n : 0;
    return ok;
}
bool Disc::load(const DiscEntry& file, std::vector<uint8_t>& bytes) const {
    bytes.resize(file.directory() ? 0 : file.size);
    return read(file, 0, bytes.data(), bytes.size(), nullptr);
}

}  // namespace nue::legacy::xbox::loader
