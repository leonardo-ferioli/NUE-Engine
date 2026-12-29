// The answers to the check of the disc (packet commands 70 and 71), and to the question which commands there are (72 and 73). A GD-ROM has a ring between its two areas with a text about it; the drive reads that and says
// what kind of disc it found. These answers are spread: between two bytes that count lie others that do not, and the byte before says how many. What the drive puts in between changes from one time to the next, so
// only what is found by those steps can matter to a program. The answers here are as long as the drive's, and have nothing in between.
#pragma once

#include "nue_legacy/dreamcast/dreamcast.hpp"

#include <cstdint>
#include <vector>

namespace nue::legacy::dreamcast::system::gdrom {

inline constexpr uint32_t kSecurityBytes = 1012, kSecurityValues = 43;

// 43 values: 1F for a GD-ROM and 10 for a CD; then for a GD-ROM its product number, its maker and the console's name, as they are at the beginning of its boot area.
std::vector<uint8_t> security_reply(GdDisc& disc);
std::vector<uint8_t> command_list();                               // 14 values

std::vector<uint8_t> spread_values(const std::vector<uint8_t>& reply, uint32_t count);          // as a program reads them. Fewer than `count`: the steps lead out of it

}  // namespace nue::legacy::dreamcast::system::gdrom
