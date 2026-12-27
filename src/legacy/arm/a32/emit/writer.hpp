// The text of one function. Every group of instructions has a file and one function `bool emit_<group>(Writer&, const Instr&)` that appends the statements for an
// instruction of its group and says so, or answers false. function.cpp puts the condition around them, the comment before, labels, polls and the ways on.
//
// In the text `c` is the context and `base` the memory (nue_legacy/arm/a32/code.h). A statement never leaves a name behind: what needs one is a block of its own, so that
// a goto never crosses an initialization. README.md in this folder describes the text as a whole.
//
// After ndskit's recomp/emit.py (MIT, Copyright (c) 2026 Samuele Voltan, commit 3d7135b; licenses/ndskit-MIT.txt): one C++ function for a guest function, instructions in
// the order of their addresses, flags where somebody reads them, and nothing decided here that the analysis has decided. Translated and changed.
#pragma once
#include "a32/passes/passes.hpp"

#include <unordered_map>
#include <unordered_set>

namespace nue::legacy::arm::tool::a32 {

// What is worked out once for a whole program.
struct Facts {
    std::unordered_map<uint32_t, uint32_t> pointers;    // words of the image that hold an address of it: where they point. Only the loader's table is right about them
    std::unordered_set<uint32_t> imports;               // words that hold an address of somebody else once the loader has been there
    ProgramFlags flags;                                 // empty: every call and every return reads all of them
    Costs costs;
};
Facts facts_of(Unit& unit, const Image& image, const Analysis& analysis);              // facts.cpp
Facts facts_of(Unit& unit);                                                            // of the program without its functions: the flags stay empty

struct Writer {
    Unit& unit;
    const Image& image;
    const Analysis& analysis;
    const CodeFunction& function;
    std::string text;
    uint32_t live = kNZCV;              // the flags that somebody reads after the instruction that is being written
    const Facts* facts = nullptr;
    uint32_t low = 0xFFFFFFFF, high = 0;                // the literals that became constants of the text lie from `low` to `high`

    template <class... A> void line(fmt::format_string<A...> format, A&&... a) { text += "        "; text += fmt::format(format, std::forward<A>(a)...); text += '\n'; }

    // ---- operands as expressions
    std::string reg(const Instr& i, int n, uint32_t extra = 0) const;                   // r15 is a constant: i.pc_read() + extra
    std::string base_register(const Instr& i) const;                                    // Rn of an address or an addition; Thumb's pc is aligned
    // The second operand. `carry`: the expression of the shifter's carry out, or "" when the carry stays as it was; a statement that has to come before both goes to
    // `before` (shifts by a register make both at once, into `sc`).
    std::string operand(const Instr& i, bool want_carry, std::string& carry, std::string& before) const;
    std::string address(const Instr& i) const;                                          // Rn +- offset, whatever the indexing
    std::string literal(const Instr& i);                                                // what a load relative to pc reads, "" when only the running guest can know
    std::string condition(uint32_t cond) const;                                         // "c.z", "!c.z", ...
    std::string condition(const Instr& before, uint32_t cond) const;                    // the same from what `before` compared or computed: compare.cpp

    // ---- places. An address or a key of the program is a number, and in a program that the console loads anywhere the number is added to where it was put
    std::string place(uint32_t address) const { return unit.program.relocatable ? fmt::format("({}_base + 0x{:X}u)", unit.program.name, address) : fmt::format("0x{:X}u", address); }
    std::string key(uint32_t target) const { return place(target); }
    std::string label(uint32_t address) const { return fmt::format("L_{:08X}", address); }
    void unimplemented(const Instr& i);                                                 // a stop in the text, and a problem
};

bool emit_data(Writer& w, const Instr& i);              // data.cpp: the 16 data-processing instructions, clz
bool emit_multiply(Writer& w, const Instr& i);          // multiply.cpp: all multiplications, saturating arithmetic of the v5te
bool emit_memory(Writer& w, const Instr& i);            // memory.cpp: single loads and stores, ldrd, strd, swp, pld
bool emit_block(Writer& w, const Instr& i);             // block.cpp: ldm, stm
bool emit_branch(Writer& w, const Instr& i);            // branch.cpp: everything that has a Site or a constant target
bool emit_system(Writer& w, const Instr& i);            // system.cpp: status register, coprocessors, svc, bkpt, hints
bool emit_media(Writer& w, const Instr& i);             // media.cpp: ARMv6 (v6k)
bool emit_vfp(Writer& w, const Instr& i);               // vfp.cpp: VFPv2 (v6k)

std::string data_value(const Writer& w, const Instr& i);                                // data.cpp: the result of a data-processing instruction, as an expression
std::string data_return(Writer& w, const Instr& i);                                     // data.cpp: the same of one that sets the flags and writes pc, after its statements
void emit_jump(Writer& w, uint32_t from, uint32_t key);                                 // branch.cpp: to a key that is known, from the instruction at `from`

// The whole function: its text goes to unit.code, its entries to unit.entries. Without `facts` it is written as if nothing were known about the rest of the program.
void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function, const Facts* facts = nullptr);

}  // namespace nue::legacy::arm::tool::a32
