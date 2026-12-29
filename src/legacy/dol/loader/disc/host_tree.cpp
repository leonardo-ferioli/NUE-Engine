#include "disc/host_tree.hpp"

#include "disc/host_file.hpp"
#include "nue/storage.h"

#include <algorithm>
#include <utility>

namespace nue::legacy::dol::loader {
namespace {

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
bool same(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return lower(x) == lower(y); });
}
bool before(const HostEntry& a, const HostEntry& b) {
    return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(), [](char x, char y) { return uint8_t(lower(x)) < uint8_t(lower(y)); });
}
bool plain(std::string_view name) {
    if (name.ends_with('.') || name.ends_with(' ')) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { return c >= 0x20 && c < 0x7F && std::string_view("<>:\"\\|?*").find(c) == std::string_view::npos; });
}

HostEntry* claim(HostEntry* e) {
    if (e) e->claimed = true;
    return e;
}

// Several names of a Linux host can be one for the console: the one that is the same to the letter comes first.
HostEntry* by_name(HostFolder& folder, const FstEntry& e) {
    HostEntry* found = nullptr;
    for (HostEntry& h : folder.entries) {
        if (h.claimed || (h.folder >= 0) != e.directory || !same(h.name, e.name)) continue;
        if (h.name == e.name) return claim(&h);
        if (!found) found = &h;
    }
    return claim(found);
}

HostEntry* what_is_left(HostFolder& folder, const FstEntry& e) {
    if (plain(e.name)) return nullptr;
    HostEntry* found = nullptr;
    for (HostEntry& h : folder.entries) {
        if (h.claimed || (h.folder >= 0) != e.directory || (!e.directory && h.size != e.size)) continue;
        if (found) return nullptr;                                              // two could be it
        found = &h;
    }
    return claim(found);
}
}  // namespace

HostTree list_tree(const std::string& path) {
    HostTree tree;
    tree.folders.push_back({path, {}});
    for (size_t n = 0; n < tree.folders.size(); ++n) {                          // it grows on the way; a deque does not move what it holds
        HostFolder& folder = tree.folders[n];
        nue_vfs_list(folder.path.c_str(), [](void* to, const nue_dir_entry* e) -> nue_bool {
            if (e->kind != NUE_ENTRY_FILE && e->kind != NUE_ENTRY_DIRECTORY) return NUE_TRUE;
            HostEntry h;
            h.name = e->name;
            h.size = e->kind == NUE_ENTRY_FILE ? e->size : 0;
            h.folder = e->kind == NUE_ENTRY_DIRECTORY ? 0 : -1;
            static_cast<HostFolder*>(to)->entries.push_back(std::move(h));
            return NUE_TRUE;
        }, &folder);
        std::sort(folder.entries.begin(), folder.entries.end(), before);
        for (HostEntry& h : folder.entries) {
            if (h.folder < 0) continue;
            h.folder = int32_t(tree.folders.size());
            tree.folders.push_back({join(folder.path, h.name), {}});
        }
    }
    return tree;
}

std::vector<const HostEntry*> match(std::span<const FstEntry> table, HostTree& tree) {
    std::vector<const HostEntry*> all(table.size());
    std::vector<std::pair<uint32_t, int32_t>> work = {{0, 0}};                  // directories of the table, and which folder they are
    while (!work.empty()) {
        const auto [directory, number] = work.back();
        work.pop_back();
        HostFolder& folder = tree.folders[size_t(number)];
        const uint32_t last = table[directory].next;
        for (uint32_t n = directory + 1; n < last; n = table[n].next) all[n] = by_name(folder, table[n]);
        for (uint32_t n = directory + 1; n < last; n = table[n].next) {
            if (!all[n]) all[n] = what_is_left(folder, table[n]);
            if (all[n] && table[n].directory) work.push_back({n, all[n]->folder});
        }
    }
    return all;
}

}  // namespace nue::legacy::dol::loader
