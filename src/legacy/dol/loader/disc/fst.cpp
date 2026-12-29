// The file system table: twelve bytes for each entry, and the names behind the last one.
//
//   byte 0      1 for a directory              bytes 1 to 3    where its name begins among the names
//   bytes 4-7   file: offset on the disc (Wii: divided by 4)      directory: number of the directory it is in
//   bytes 8-11  file: size                                        directory: number of the first entry behind what it holds; of entry 0, how many there are
#include "nue_legacy/dol/loader/disc.hpp"

#include "read.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::dol {
namespace {
constexpr uint32_t kEntry = 12;

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
bool same(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return lower(x) == lower(y); });
}
}  // namespace

bool parse_fst(std::span<const uint8_t> table, unsigned offset_shift, std::vector<FstEntry>& out, std::string* error) {
    using namespace loader;
    out.clear();
    if (table.size() < kEntry) return give(error, "fst.bin: %zu bytes, less than one entry", table.size());
    if (table[0] == 0) return give(error, "fst.bin: the first entry is no directory");
    const uint32_t count = be32(table, 8);
    if (count == 0 || !within(0, uint64_t(count) * kEntry, table.size())) return give(error, "fst.bin: %u entries do not fit into %zu bytes", count, table.size());
    const std::span<const uint8_t> names = table.subspan(size_t(count) * kEntry);

    std::vector<FstEntry> all(count);
    all[0].directory = true;
    all[0].next = count;
    std::vector<uint32_t> inside = {0};                                         // the directories around the present entry
    for (uint32_t n = 1; n < count; ++n) {
        const size_t at = size_t(n) * kEntry;
        while (all[inside.back()].next == n) inside.pop_back();                 // the root's `next` is count, which n never is
        FstEntry& e = all[n];
        e.directory = table[at] != 0;
        e.parent = inside.back();
        const uint32_t name = be32(table, at) & 0xFFFFFF, first = be32(table, at + 4), second = be32(table, at + 8);
        if (name >= names.size()) return give(error, "fst.bin: the name of entry %u is outside the table", n);
        const std::span<const uint8_t> behind = names.subspan(name);
        const auto end = std::find(behind.begin(), behind.end(), uint8_t(0));
        if (end == behind.end()) return give(error, "fst.bin: the name of entry %u has no end", n);
        e.name.assign(behind.begin(), end);
        if (e.name.empty() || e.name.find('/') != std::string::npos) return give(error, "fst.bin: entry %u has a name that no path can hold", n);
        if (e.directory) {
            if (first != e.parent) return give(error, "fst.bin: directory %u (%s) is in directory %u, and says %u", n, e.name.c_str(), e.parent, first);
            if (second <= n || second > all[e.parent].next)
                return give(error, "fst.bin: directory %u (%s) ends with entry %u, and the one around it with %u", n, e.name.c_str(), second, all[e.parent].next);
            e.next = second;
            if (second > n + 1) inside.push_back(n);                            // an empty one is around nothing
        } else {
            e.offset = uint64_t(first) << offset_shift;
            e.size = second;
            e.next = n + 1;
        }
    }
    out = std::move(all);
    return true;
}

std::vector<uint8_t> write_fst(std::span<const FstEntry> entries, unsigned offset_shift) {
    std::vector<uint8_t> table(entries.size() * kEntry);
    const auto put = [&](size_t at, uint32_t value) { ppc::to_be<uint32_t>(table.data() + at, value); };
    uint32_t name = 0;
    for (size_t n = 0; n < entries.size(); ++n) {
        const FstEntry& e = entries[n];
        put(n * kEntry, uint32_t(e.directory) << 24 | (n ? name & 0xFFFFFF : 0));
        put(n * kEntry + 4, e.directory ? e.parent : uint32_t(e.offset >> offset_shift));
        put(n * kEntry + 8, e.directory ? e.next : e.size);
        if (n) name += uint32_t(e.name.size()) + 1;
    }
    table.reserve((table.size() + name + 3) & ~size_t(3));
    for (size_t n = 1; n < entries.size(); ++n) {
        table.insert(table.end(), entries[n].name.begin(), entries[n].name.end());
        table.push_back(0);
    }
    table.resize((table.size() + 3) & ~size_t(3));                              // boot.bin has its size divided by 4
    return table;
}

// As the console's DVDConvertPathToEntrynum, with the root as the current directory: a separator at the start of a name leads back to the root, also inside a path, and
// a name with a separator behind it can only be a directory.
int32_t find_entry(std::span<const FstEntry> entries, std::string_view path) {
    if (entries.empty()) return -1;
    uint32_t at = 0;
    while (!path.empty()) {
        if (path[0] == '/') {
            at = 0;
            path.remove_prefix(1);
            continue;
        }
        const size_t end = path.find('/');
        const std::string_view name = path.substr(0, end);
        const bool inside = end != std::string_view::npos;
        if (name == "..") at = entries[at].parent;
        else if (name != ".") {
            uint32_t n = at + 1;
            const uint32_t last = std::min(entries[at].next, uint32_t(entries.size()));
            while (n < last && ((inside && !entries[n].directory) || !same(entries[n].name, name))) n = std::max(entries[n].next, n + 1);
            if (n >= last) return -1;
            at = n;
        }
        path.remove_prefix(inside ? end + 1 : path.size());
    }
    return int32_t(at);
}

}  // namespace nue::legacy::dol
