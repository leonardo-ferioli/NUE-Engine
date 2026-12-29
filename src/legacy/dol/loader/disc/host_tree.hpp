// What a folder of the host holds, and which of its files are the ones of a disc's table.
#pragma once
#include "nue_legacy/dol/loader/disc.hpp"

#include <deque>

namespace nue::legacy::dol::loader {

struct HostEntry {
    std::string name;
    uint64_t size = 0;
    int32_t folder = -1;                    // of a directory: its number in HostTree::folders
    bool claimed = false;                   // an entry of the table is this one
};
struct HostFolder { std::string path; std::vector<HostEntry> entries; };        // in the order of their names, without regard to case
struct HostTree { std::deque<HostFolder> folders; };                            // 0: the folder itself

HostTree list_tree(const std::string& path);

// For each entry of the table the file or folder of the host it is, or null. Names are compared as the console does. A name that is not plain ASCII, or that Windows does
// not allow, was changed by whatever took the disc apart, in one of several ways: such an entry is the one that is left in its folder with its size.
std::vector<const HostEntry*> match(std::span<const FstEntry> table, HostTree& tree);

}  // namespace nue::legacy::dol::loader
