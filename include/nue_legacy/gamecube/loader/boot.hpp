// What the boot ROM and the disc's loader leave behind for a GameCube game: the program and the file table in memory, and the globals at 0x80000000.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/loader/disc.hpp"
#include "nue_legacy/dol/loader/executables.hpp"

#include <span>
#include <string>

namespace nue::legacy::gamecube {

struct BootOptions { uint32_t tv = 0 /* 0 NTSC, 1 PAL, 2 MPAL */; uint32_t console_type = 0x10000006; int64_t start_time = 0 /* seconds since 2000-01-01, 0: the host's clock */; };
// Copies the program, the file table and bi2.bin, and writes the globals. `entry`: where the game starts. The registers it finds are the bridge's business (r1 0x81566550).
bool boot(dol::Memory& memory, const dol::Disc& disc, const BootOptions& options, uint32_t& entry, std::string* error);
// The smallest start, for a program without a disc: sections, .bss and the globals.
bool boot(dol::Memory& memory, std::span<const uint8_t> dol_file, const BootOptions& options, uint32_t& entry, std::string* error);

}  // namespace nue::legacy::gamecube
