// Jumps that choose among several places: `braf Rm` and `jmp @Rm` (and calls, `bsrf` and `jsr`) whose register was computed from an index.
//
// The compilers have one idea in many spellings: compare the index with the number of cases, scale it, read an entry of a table, jump there or that far from somewhere. constants.hpp has already undone the spelling:
// it says that the register holds, for example, "0x8C010034 plus the 16 bits with sign at 0x8C01003C + 2 * i", and that a comparison left i at 2 or less. Shape says it in the words of a table, and three files know
// which of them are one:
//   tables_hitachi.cpp    the switch of Hitachi's compiler, the absolute tables and the shift ladders of its library
//   tables_gcc.cpp        GCC's: next to the jump, relative to it or to the table itself, 8 or 16 bits, or absolute
//   tables_asm.cpp        written by hand: without a comparison, records, runs of `bra` with no table, a jump into the middle of straight code
#pragma once

#include "analyse/constants.hpp"

namespace nue::legacy::sh::recomp::discovery {

struct TableContext {
    const SectionMap& map;
    const Walk& walk;
    const Constants& constants;
    const State& state;                      // before the jump
};

// The numbers that a value goes through when its index goes through its own, in that order.
struct Steps {
    bool bounded = false;                    // all of them are in `values`
    std::vector<uint32_t> values;
    uint32_t first = 0, step = 0;            // without a bound: where it begins if the index begins at 0, and how far apart they are
};
// `least`: values that are closer together than this are the same entry (an index that already counts bytes).
Steps steps_of(const TableContext& c, Value v, uint32_t least);

struct Shape {
    uint32_t jump = 0;
    bool relative = false;                   // braf, bsrf
    // Where it goes: base + factor * entry, when it reads one. Otherwise `steps` are the places themselves.
    bool reads = false;
    uint32_t base = 0, factor = 0;
    unsigned bits = 0;                       // of an entry
    bool is_signed = false;
    Steps steps;                             // addresses of the entries
    bool absolute() const { return reads && bits == 32 && base == 0 && factor == 1; }
};

struct Rules {
    uint32_t within = 0;                     // targets are at most this far from the jump; 0: anywhere in the section
    size_t least = 1;                        // entries
    bool ahead = false;                      // targets lie behind the table
};
// Reads the entries, as the code reads them. A table never runs into its own targets: it ends at the first one that lies behind its beginning. With a bound, every entry before that must lead to code; without one the
// table ends where they stop doing so.
bool read_entries(const TableContext& c, const Shape& shape, const Rules& rules, FoundTable* out);
// Code can begin at `a`, as far as anybody can tell.
bool leads_to_code(const TableContext& c, uint32_t a);

bool hitachi_table(const TableContext& c, const Shape& shape, FoundTable* out);
bool gcc_table(const TableContext& c, const Shape& shape, FoundTable* out);
bool asm_table(const TableContext& c, const Shape& shape, FoundTable* out);

// The jump at `i` through a register that is not a number. `target`: the register, for braf and bsrf with the address that it counts from.
bool find_table(const TableContext& c, const Instruction& i, Value target, FoundTable* out);

}  // namespace nue::legacy::sh::recomp::discovery
