// A cartridge image: byte order, header, and what the console's boot code leaves in memory before the game starts. The boot code itself is Nintendo's, is in every image, and never runs here.
#pragma once

#include "nue_legacy/mips/program.hpp"
#include "nue_legacy/n64/n64.hpp"

namespace nue::legacy::n64 {

struct RomHeader {
    uint32_t boot_address = 0;                             // as the header has it
    uint32_t entry = 0;                                    // corrected for the version of the boot code
    char title[21] = {};
    char code[5] = {};                                     // category, two characters, destination: "NZSE"
    uint8_t version = 0;
    unsigned cic = 6102;                                   // which boot code: 6101, 6102, 6103, 6105, 6106
    Region region = Region::ntsc;
};

// .z64, .v64 and .n64 to the console's own order, in place. False when the first word is none of the three.
bool normalise_rom(std::vector<uint8_t>* rom);
bool parse_rom(std::span<const uint8_t> rom, RomHeader* out, std::string* error);
inline constexpr uint32_t kBootOffset = 0x1000, kBootBytes = 0x100000;                       // the first mebibyte after the header and the boot code
// Copies the boot segment to the entry address and writes the values that libultra reads at 0x80000300. `rdram`: zeroed. Returns the bytes copied: Machine::loaded(kBootOffset, ...).
uint32_t place_boot(std::span<const uint8_t> rom, const RomHeader& header, uint8_t* rdram, uint32_t rdram_bytes);

// The code of a game for the recompiler, described by the project: a TOML file with its sections (ROM offset, address, size), functions and relocations, in the form that decompilation projects write
//     [[section]]  name, rom, vram, size, relocatable (optional), functions = [ {name, vram, size} ], relocs = [ {type, vram, target_vram} ]
bool program_from_symbols(std::span<const uint8_t> rom, const std::string& symbols_toml, mips::Program* out, std::string* error);

}  // namespace nue::legacy::n64
