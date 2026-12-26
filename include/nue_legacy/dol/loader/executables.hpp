// The executables of GameCube and Wii: DOL (the program) and REL (code the game loads while it runs). Used by the console's tool, which writes a ppc::Program for the
// recompiler, and by the running game. Everything is checked: a damaged file gives an error, never a wrong image.
#pragma once
#include "nue_legacy/ppc/program.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nue::legacy::dol {

struct DolSection { uint32_t offset, address, size; bool text; };
struct Dol {
    std::vector<DolSection> sections;       // the used ones, text first
    uint32_t bss_address = 0, bss_size = 0; // spans .bss, .sbss and .sbss2 with small data in between: clear it before the sections are copied
    uint32_t entry = 0;
};
bool parse_dol(std::span<const uint8_t> file, Dol& dol, std::string* error);

struct RelSection { uint32_t offset, size; bool execute; };         // offset 0 with a size: .bss
struct RelImport { uint32_t module, offset; };                      // offset of its relocation list in the file
struct Rel {
    uint32_t id = 0, version = 0, bss_size = 0, align = 0, bss_align = 0, fix_size = 0;
    std::vector<RelSection> sections;
    std::vector<RelImport> imports;
    struct Place { uint8_t section = 0; uint32_t offset = 0; } prolog, epilog, unresolved;      // section 0: none
};
bool parse_rel(std::span<const uint8_t> file, Rel& rel, std::string* error);

enum RelType : uint8_t {
    kNone = 0, kAddr32 = 1, kAddr24 = 2, kAddr16 = 3, kAddr16Lo = 4, kAddr16Hi = 5, kAddr16Ha = 6, kAddr14 = 7, kAddr14Taken = 8, kAddr14NotTaken = 9, kRel24 = 10, kRel14 = 11,
    kRel14Taken = 12, kRel14NotTaken = 13, kNop = 201, kSection = 202, kEnd = 203, kMarkRef = 204,
};
struct RelRelocation { RelType type; uint8_t section; uint32_t offset; uint32_t target_module; uint8_t target_section; uint32_t addend; };    // resolved places: no 201, 202, 203
bool relocations(std::span<const uint8_t> file, const Rel& rel, std::vector<RelRelocation>& out, std::string* error);
// Writes one relocation. `place` is where the word is, `target` the address it means; false for a branch that does not reach.
bool relocate(RelType type, uint8_t* word, uint32_t place, uint32_t target);

// The names and sizes of functions, for a game that has them: a CodeWarrior linker map, or lines of `address size name` (a port's own list).
struct Symbol { uint32_t address = 0, size = 0; std::string name; std::string object; bool function = false; };
bool parse_map(std::string_view text, std::vector<Symbol>& out, std::string* error);
bool parse_symbols(std::string_view text, std::vector<Symbol>& out, std::string* error);

// What the recompiler gets. The program: sections, .bss, entry, the symbols as function starts, r2 and r13 when __init_registers shows them.
ppc::Program make_program(std::span<const uint8_t> dol_file, const Dol& dol, ppc::Cpu cpu, std::span<const Symbol> symbols, std::string name);
// A module: relocatable, every relocation a Target or a CodePointer, prolog, epilog and unresolved among the functions.
ppc::Program make_program(std::span<const uint8_t> rel_file, const Rel& rel, ppc::Cpu cpu, std::span<const Symbol> symbols, std::string name);

}  // namespace nue::legacy::dol
