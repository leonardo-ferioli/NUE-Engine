// A guest program as nue_mips_recomp and the loaders see it: sections with their bytes, symbols, relocations, imports. Each console's loader turns its own formats (PS-X EXE, ELF, IRX, PRX, a ROM
// with its list of segments) into this, once at build time for the recompiler and again at run time for the guest's memory, so both see the same program.
//
// save() and load() write and read it as a file, `.nmp`, which is what a console's `nue_<console>_program` tool gives to the recompiler. The file holds the game's code: it is made
// from the project's own files on the developer's machine and is never part of NUE.
#pragma once

#include "nue_legacy/mips/profile.hpp"

#include <string>
#include <vector>

namespace nue::legacy::mips {

enum class SymbolKind : uint8_t { function, data, unknown };
// R_MIPS_* that change an instruction or a word, with the ELF numbers.
enum class RelocationType : uint8_t { none = 0, abs16 = 1, abs32 = 2, jump26 = 4, high16 = 5, low16 = 6, gp16 = 7 };

struct ProgramSection {
    std::string name;
    uint32_t address = 0;              // where it is linked, and where it runs unless it is relocatable
    uint32_t size = 0;                 // in memory: `bytes`, then zeros
    std::vector<uint8_t> bytes;        // as the guest's memory holds them, after the loader applied the relocations for `address`
    bool code = false, writable = false, relocatable = false;
    uint64_t key = 0;                  // CodeSection::key
};
struct ProgramSymbol {
    std::string name;
    uint32_t section = 0;              // index in Program::sections
    uint32_t offset = 0, size = 0;     // size 0: not known
    SymbolKind kind = SymbolKind::unknown;
};
struct ProgramRelocation {             // the word at sections[section].bytes[offset] depends on where sections[target_section] is
    uint32_t section = 0, offset = 0;
    RelocationType type = RelocationType::none;
    uint32_t target_section = 0, target_offset = 0;
};
struct ProgramImport {
    std::string library, name;         // either may be empty
    uint32_t id = 0;                   // PSP: NID. PlayStation 2 I/O modules: ordinal
    uint32_t address = 0;              // of the stub, or of the function to replace
};

struct Program {
    Profile profile = Profile::none;
    std::string name;
    uint32_t entry = 0, gp = 0;        // 0: none
    std::vector<ProgramSection> sections;
    std::vector<ProgramSymbol> symbols;
    std::vector<ProgramRelocation> relocations;
    std::vector<ProgramImport> imports;

    // The section whose memory holds `address`, or null. The first one, when several are linked at the same place.
    const ProgramSection* section_at(uint32_t address) const;
    // The 32-bit word at `address` in the guest's byte order; false outside every section.
    bool read_word(uint32_t address, uint32_t* out) const;

    std::vector<uint8_t> save() const;
    static bool load(const uint8_t* data, size_t bytes, Program* out, std::string* error);
    bool save_file(const std::string& path) const;
    static bool load_file(const std::string& path, Program* out, std::string* error);
};

}  // namespace nue::legacy::mips
