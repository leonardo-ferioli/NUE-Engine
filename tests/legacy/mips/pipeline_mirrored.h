// runtime_header of a test guest whose memory is seen at three addresses, as on the PlayStation: 0x00000000, 0x80000000 and 0xA0000000 are the same bytes, and 0x1F801000 to 0x1F802FFF are devices.
#pragma once

#include "nue_legacy/mips/memory.hpp"

namespace nue::legacy::mips::test {
struct MirroredMemory {
    static constexpr bool big_endian = false;
    static constexpr bool has_devices = true;
    static constexpr uint32_t code_mask = 0x1FFFFFFFu;
    static constexpr uint32_t fold(uint32_t a) { return a & 0x1FFFFFFFu; }
    static constexpr bool is_device(uint32_t a) { return (a & 0x1FFFFFFFu) - 0x1F801000u < 0x2000u; }
};
}  // namespace nue::legacy::mips::test

#define MIPS_MEMORY ::nue::legacy::mips::test::MirroredMemory
