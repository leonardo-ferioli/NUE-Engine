// The text of one function. Every group of instructions has a file and one function `bool emit_<group>(Writer&, const Instr&)` that appends the statements for an
// instruction of its group and says so, or answers false. The writer puts the condition around them, the comment before and the label.
//
// In the text `c` is the context and `base` the memory (nue_legacy/arm/a32/code.h). A statement never leaves a name behind: what needs one is a block of its own, so that
// a goto never crosses an initialization.
#pragma once
#include "a32/analyse/function.hpp"

namespace nue::legacy::arm::tool::a32 {

enum : uint32_t { kN = 8, kZ = 4, kC = 2, kV = 1, kNZCV = 15 };

struct Writer {
    Unit& unit;
    const Image& image;
    const Analysis& analysis;
    const CodeFunction& function;
    std::string text;
    uint32_t live = kNZCV;              // the flags that somebody reads after the instruction that is being written (liveness.cpp); all until it exists

    template <class... A> void line(fmt::format_string<A...> format, A&&... a) { text += "        "; text += fmt::format(format, std::forward<A>(a)...); text += '\n'; }

    // ---- operands as expressions
    std::string reg(const Instr& i, int n, uint32_t extra = 0) const;                   // r15 is a constant: i.pc_read() + extra
    std::string base_register(const Instr& i) const;                                    // Rn of an address or an addition; Thumb's pc is aligned
    // The second operand. `carry`: the expression of the shifter's carry out, or "" when the carry stays as it was; a statement that has to come before both goes to
    // `before` (shifts by a register make both at once, into `sc`).
    std::string operand(const Instr& i, bool want_carry, std::string& carry, std::string& before) const;
    std::string address(const Instr& i) const;                                          // Rn +- offset, whatever the indexing
    std::string condition(uint32_t cond) const;                                         // "c.z", "!c.z", ...
    std::string label(uint32_t address) const { return fmt::format("L_{:08X}", address); }
    std::string key(uint32_t target) const { return fmt::format("0x{:X}u", target); }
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

// The whole function: its text goes to unit.code, its entries to unit.entries.
void emit(Unit& unit, const Image& image, const Analysis& analysis, const CodeFunction& function);

}  // namespace nue::legacy::arm::tool::a32
