// The places are those of psx-spx ("BIOS Memory Map", "BIOS Versions"); the texts are ours. The character sets (from 0xBFC64000 on) are the kernel's to fill (ps1/system).
#include "rom.hpp"

#include "nue_legacy/mips/endian.hpp"

#include <cstdio>
#include <cstring>

namespace nue::legacy::ps1 {

void write_rom(uint8_t* rom, char region) {
    mips::store_guest<uint32_t, false>(rom + 0x100, 0x19951204u);            // the date of the kernel, in BCD: the one that most consoles have
    mips::store_guest<uint32_t, false>(rom + 0x104, 3u);                     // the kind of machine: a console
    std::memcpy(rom + 0x108, "NUE kernel", 11);
    // 32 characters and the region at 0xBFC7FF52. Real ones begin with these words, and a program exists that takes the machine for a development system when the first letter is another.
    char text[40];
    std::snprintf(text, sizeof text, "%-32s%c", "System ROM Version 3.0 NUE", region);
    std::memcpy(rom + 0x7FF32, text, 34);
}

}  // namespace nue::legacy::ps1
