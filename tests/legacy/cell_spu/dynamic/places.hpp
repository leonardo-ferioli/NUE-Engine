// Where the programs of this test lie: in the memory of the console, and where they are brought to.
#pragma once
#include <cstdint>

namespace nue::legacy::cell_spu::test {

inline constexpr uint32_t kPlace = 0x8000, kBytes = 128, kTag = 3;
inline constexpr uint32_t kSecond = 0x10000, kThird = 0x20000;      // addresses of the console's memory

}  // namespace nue::legacy::cell_spu::test
