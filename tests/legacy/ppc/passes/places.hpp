// Where things are in the guests of this folder, for the programs that write them and the ones that run them.
#pragma once
#include <cstdint>

namespace nue::legacy::ppc::test {

inline constexpr uint32_t kCode = 0x80003100, kData = 0x80600000, kDataBytes = 0x1000;

// The block that a function of `every` gets in r3: its operands, room for what it leaves, and a piece of memory for loads and stores.
inline constexpr uint32_t kGprs = 0, kFprs = 0x40, kVectors = 0x80, kXerWord = 0xC0, kCrWord = 0xC4, kCtrWord = 0xC8, kOut = 0x100, kMemory = 0x200, kBlock = 0x400;

}  // namespace nue::legacy::ppc::test
