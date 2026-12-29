// What programs look for in the console's ROM. There is no ROM here: 512 KiB of zeros with a few fields of our own.
#pragma once

#include <cstdint>

namespace nue::legacy::ps1 {

// `rom`: the 512 KiB at 0x1FC00000.
void write_rom(uint8_t* rom, char region);

}  // namespace nue::legacy::ps1
