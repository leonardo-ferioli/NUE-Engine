// runtime_header of a test guest with the memory of vector unit 0 where the Emotion Engine sees it: 0x11000000 to 0x1100FFFF are the 64 KiB from 0xC0000 on of the test's megabyte, and 0x10000000 to 0x1000FFFF are
// devices.
#pragma once

#include "nue_legacy/mips/memory.hpp"

namespace nue::legacy::mips::test {
struct UnitMemory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = true;
    static constexpr uint32_t code_mask = 0xFFFFFFFFu;
    static constexpr uint32_t fold(uint32_t a) { return a >> 24 == 0x11 ? 0x000C0000u | (a & 0xFFFFu) : a; }
    static constexpr bool is_device(uint32_t a) { return a - 0x10000000u < 0x10000u; }
};
}  // namespace nue::legacy::mips::test

#define MIPS_MEMORY ::nue::legacy::mips::test::UnitMemory
