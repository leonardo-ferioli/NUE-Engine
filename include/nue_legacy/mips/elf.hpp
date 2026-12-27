// ELF32 for MIPS, both byte orders: what the PlayStation 2 (ELF, IRX), the PSP (PRX), and the ELF files of decompilation projects have in common. It reads headers and tables and
// checks that they lie inside the file; what a segment, a section type or a relocation means on a console is that console's loader's business.
#pragma once

#include "nue_legacy/mips/program.hpp"

namespace nue::legacy::mips {

struct ElfSegment { uint32_t type = 0, offset = 0, vaddr = 0, paddr = 0, filesz = 0, memsz = 0, flags = 0, align = 0; };
struct ElfSection { std::string name; uint32_t type = 0, flags = 0, addr = 0, offset = 0, size = 0, link = 0, info = 0, addralign = 0, entsize = 0; };
struct ElfSymbol { std::string name; uint32_t value = 0, size = 0; uint8_t info = 0, other = 0; uint16_t section = 0; };
struct ElfRelocation { uint32_t offset = 0, info = 0; };          // SHT_REL. The type is info & 0xFF, the symbol info >> 8 (Sony's formats give the upper bits other meanings)

struct ElfFile {
    bool big_endian = false;
    uint16_t type = 0, machine = 0;
    uint32_t entry = 0, flags = 0;
    std::vector<ElfSegment> segments;
    std::vector<ElfSection> sections;
    std::vector<ElfSymbol> symbols;                               // of the first SHT_SYMTAB
    std::vector<uint8_t> file;

    // False with a message when it is not an ELF32 for MIPS or a table lies outside the file.
    static bool parse(const uint8_t* data, size_t bytes, ElfFile* out, std::string* error);
    uint16_t u16(uint32_t file_offset) const;                     // 0 outside the file
    uint32_t u32(uint32_t file_offset) const;
    const uint8_t* bytes(uint32_t file_offset, uint32_t size) const;       // null outside the file
    std::vector<ElfRelocation> relocations(const ElfSection& section) const;
    const ElfSection* find(const char* name) const;
};

// A plain ELF as a Program: one ProgramSection per allocated section (or per PT_LOAD segment when there is no section table), its symbols, and its SHT_REL tables. For ELF files linked at a fixed address:
// PlayStation 2 executables and what decompilation projects build.
bool program_from_elf(const ElfFile& elf, Profile profile, Program* out, std::string* error);

}  // namespace nue::legacy::mips
