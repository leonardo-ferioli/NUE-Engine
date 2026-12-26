// What the Wii's menu, the disc's loader and IOS leave behind for a game: the program and the file table in memory, and the globals at 0x80000000 and 0x80003100.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/loader/disc.hpp"
#include "nue_legacy/dol/loader/executables.hpp"

#include <array>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::wii {

struct BootOptions { bool pal = false; uint32_t ios = 0; /* 0: the one in the disc's tmd.bin, or 56 */ std::array<uint8_t, 0x100> setting_txt{}; int64_t start_time = 0; };
bool boot(dol::Memory& memory, const dol::Disc& disc, const BootOptions& options, uint32_t& entry, std::string* error);
bool boot(dol::Memory& memory, std::span<const uint8_t> dol_file, const BootOptions& options, uint32_t& entry, std::string* error);
struct IosMemory { uint32_t end, arena_end, ipc_begin, ipc_end, version, date; };          // what an IOS of that number writes about the second memory
IosMemory ios_memory(uint32_t ios);
uint32_t tmd_ios(std::span<const uint8_t> tmd);                                            // the IOS a title asks for; 0: not a tmd
uint64_t tmd_title(std::span<const uint8_t> tmd);

// RSO modules, with their imports by name. Few games have them.
struct Rso { dol::Rel layout; struct Name { std::string name; uint32_t section, offset; }; std::vector<Name> exports, imports; };
bool parse_rso(std::span<const uint8_t> file, Rso& rso, std::string* error);

}  // namespace nue::legacy::wii
