// What the program that writes the guest and the one that runs it both know about the routine.
#pragma once
#include "nue_legacy/ppc/module.h"

#include <cstdint>
#include <vector>

namespace nue::legacy::ppc::test {

#if defined(CHURCH_CELL)
inline constexpr Cpu kChurchCpu = Cpu::Cell;
#elif defined(CHURCH_ESPRESSO)
inline constexpr Cpu kChurchCpu = Cpu::Espresso;
#else
inline constexpr Cpu kChurchCpu = Cpu::Broadway;
#endif
inline constexpr uint32_t kChurchCode = 0x01000000;                     // TEST_BA: absolute branches lead here
inline constexpr uint32_t kNop = 0x60000000;

inline uint32_t word_at(const std::vector<uint8_t>& code, size_t at) { return uint32_t(code[at]) << 24 | uint32_t(code[at + 1]) << 16 | uint32_t(code[at + 2]) << 8 | code[at + 3]; }
inline void set_word(std::vector<uint8_t>& code, size_t at, uint32_t w) { for (int k = 0; k < 4; ++k) code[at + size_t(k)] = uint8_t(w >> (24 - 8 * k)); }

}  // namespace nue::legacy::ppc::test
