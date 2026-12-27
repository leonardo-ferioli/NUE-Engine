// Where make_guest.cpp puts things and run.cpp looks for them.
#pragma once
#include <cstdint>

namespace x87_guest {
inline constexpr uint32_t kCode = 0x11000, kData = 0x20000, kDataBytes = 0x4000;
inline constexpr uint32_t kF32 = kData, kF64 = kData + 8, kI32 = kData + 0x10, kI16 = kData + 0x14, kTwo = kData + 0x18, kSeven = kData + 0x1C;       // 3 as float, double and integers; 2, 7
inline constexpr uint32_t kTemporary = kData + 0x20, kControl24 = kData + 0x30, kControlUp = kData + 0x32;
inline constexpr uint32_t kForms = kData + 0x1000, kCompares = kData + 0x1800, kMisc = kData + 0x2000, kImages = kData + 0x3000;

// The six operations of D8 DA DC DE with their digits, st0 = 7, st1 = 2, memory = 3.
struct Operation { int digit; const char* name; };
inline constexpr Operation kOperations[] = {{0, "add"}, {1, "mul"}, {4, "sub"}, {5, "subr"}, {6, "div"}, {7, "divr"}};
}  // namespace x87_guest
