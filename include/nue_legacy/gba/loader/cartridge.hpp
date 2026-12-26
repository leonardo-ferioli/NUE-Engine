// Game Boy Advance cartridge images: a flat ROM, a multiboot image, or the ELF that one of them was made from.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <array>
#include <optional>

namespace nue::legacy::gba {

enum class SaveKind : uint8_t { None, Sram, Flash64, Flash128, Eeprom /* its size shows with the first transfer */, Eeprom512, Eeprom8K };

struct Cartridge {
    std::string title, code, maker;             // "NUE TEST", "ZNUE", "00"
    uint8_t version = 0;
    bool multiboot = false;                     // runs at 0x02000000 and not at 0x08000000
    bool header_ok = true;                      // the fixed byte and the checksum. Homebrew often has them wrong: worth a line in the log, no more
    SaveKind save = SaveKind::None;             // from the tag of the save library in the image
    bool clock = false;                         // the tag of the clock library is there
    std::vector<uint8_t> rom;
    std::array<uint8_t, 32> sha256{};           // of `rom`: Program::id
};

// A range of code that the start-up copies to work RAM and runs there.
struct Copy { uint32_t from = 0, to = 0, bytes = 0; bool thumb = false; };

std::optional<Cartridge> read_cartridge(std::span<const uint8_t> file, bool multiboot, std::string* error);
// The program for the recompiler. `copies` come from the port's configuration, from the ELF, or from find_copies().
arm::Program to_program(const Cartridge& cartridge, const std::string& name, std::span<const Copy> copies);
std::vector<Copy> find_copies(const Cartridge& cartridge);                                  // what the start-up code copies, as far as it can be read without running it

}  // namespace nue::legacy::gba
