// Where make_guest.cpp puts things and the run_*.cpp look for them.
#pragma once
#include <cstdint>

namespace simd_guest {
inline constexpr uint32_t kCode = 0x11000, kData = 0x40000, kDataBytes = 0x4000;
inline constexpr uint32_t kD = kData + 0x104, kS = kData + 0x129;                           // the operands of the instructions of the list: no multiples of 16
inline constexpr uint32_t kMxcsrDefault = kData, kTemporary = kData + 0x10, kSignMask = kData + 0x20, kOnes = kData + 0x30;
inline constexpr uint32_t kIn = kData + 0x1000, kMore = kData + 0x1804, kOut = kData + 0x2004;
inline constexpr uint32_t kChip = 0xFD000000, kSecondView = 0xF0000000;                     // registers of a chip, and memory once more
}  // namespace simd_guest
