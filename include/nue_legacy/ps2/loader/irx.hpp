// The executables of the PlayStation 2. The game's ELF is plain (mips/elf.hpp); a module for the I/O processor (IRX) is a relocatable ELF with Sony's own section types, whose loader applies every
// relocation against the address of its one segment, and with imports and exports as tables inside its code.
#pragma once

#include "nue_legacy/mips/elf.hpp"

#include <map>
#include <span>

namespace nue::legacy::ps2 {

struct IrxImport { std::string library; uint16_t version = 0; uint32_t ordinal = 0; uint32_t stub = 0; };       // `stub`: offset in the image
struct IrxExport { std::string library; uint16_t version = 0; uint32_t table = 0; std::vector<uint32_t> functions; };
struct Irx {
    std::string name;
    uint16_t version = 0;
    uint32_t entry = 0, gp = 0;                            // offsets from the load address
    uint32_t text_size = 0, data_size = 0, bss_size = 0;
    std::vector<uint8_t> image;                            // text and data, not relocated
    std::vector<mips::ElfRelocation> relocations;           // in the file's order: a high half is completed by the low half that follows it
    std::vector<IrxImport> imports;
    std::vector<IrxExport> exports;
    uint32_t size() const { return uint32_t(image.size()) + bss_size; }
};

bool parse_irx(std::span<const uint8_t> file, Irx* out, std::string* error);
// The image as it is in memory at `address`: relocations applied as the console does, bss cleared.
bool relocate_irx(const Irx& irx, uint32_t address, std::vector<uint8_t>* out, std::string* error);
// For the recompiler: the module at the fixed address that the project gave it, with its imports.
bool program_from_irx(const Irx& irx, uint32_t address, mips::Program* out, std::string* error);

// The game's ELF: checks that it is one of this console, copies its segments into the EE's memory (base of the arena) and says where it starts.
struct EeImage { uint32_t entry = 0, gp = 0, end = 0; };   // end: the first address after the last segment
bool place_ee_elf(const mips::ElfFile& elf, uint8_t* ee_base, EeImage* out, std::string* error);

// SYSTEM.CNF: BOOT2, VER, VMODE and any other line, by name.
std::map<std::string, std::string> parse_system_cnf(const std::string& text);

}  // namespace nue::legacy::ps2
