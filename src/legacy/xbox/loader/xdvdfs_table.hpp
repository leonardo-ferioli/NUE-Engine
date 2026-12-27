// One directory of a disc: a binary tree of entries, ordered by name, in a table of whole sectors.
//
//   u16 left, right     entries of smaller and of greater names, as offsets in the table in units of 4 bytes. 0: none
//   u32 sector, size    where the file or the table of the directory is
//   u8 attributes, length of the name; then the name
//
// An entry begins at a multiple of 4 and does not cross into another sector: what is left of a sector is filled with FF. So is the table of an empty directory.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::xbox::loader {

struct TableEntry { std::string name; uint32_t sector, size; uint8_t attributes; };     // the name in the console's bytes

inline constexpr uint32_t kLongestTable = 4 * 0xFFFE + 14 + 255;                        // as far as offsets reach
// The entries in the order in which the tree leads to them. False: the table is damaged, and `why` goes on after the directory's name.
bool read_table(std::span<const uint8_t> table, std::vector<TableEntry>& entries, std::string& why);

}  // namespace nue::legacy::xbox::loader
