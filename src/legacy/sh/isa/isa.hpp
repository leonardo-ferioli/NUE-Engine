// The instructions of the SuperH: one table (table.inc), one decoder. The analysis, the emitter, the interpreter and the assembler of the tests all read it, so none of them has an idea of its own about what a
// word means.
//
//   const Instruction i = decode(0x8C010000, 0xE004, Profile::sh4);        i.op == Op::mov_imm, i.n == 0, i.simm() == 4
#pragma once

#include "nue_legacy/sh/profile.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::sh::isa {

enum class Op : uint8_t {
    invalid,
#define X(name, pattern, text, level, flags) name,
#include "isa/table.inc"
#undef X
    count
};

enum Flags : uint32_t {
    kBranch = 1u << 0,             // may go elsewhere than to the next instruction
    kConditional = 1u << 1,        // by T; otherwise always
    kDelayed = 1u << 2,            // the next instruction runs before the jump takes effect
    kCall = 1u << 3,               // writes PR
    kReturn = 1u << 4,             // rts, rte
    kIndirect = 1u << 5,           // the target is in a register
    kNotInSlot = 1u << 6,          // cannot stand in a delay slot. On the SH-4 the PC-relative ones cannot either
    kPcRelative = 1u << 7,         // the address is counted from the program counter. In a slot (SH-2 only) from the branch's destination + 2
    kPrivileged = 1u << 8,
    kFpu = 1u << 9,
    kByPr = 1u << 10,              // FPSCR.PR says when it runs: single or double
    kBySz = 1u << 11,              // FPSCR.SZ says when it runs: one register or a pair
    kLoad = 1u << 12, kStore = 1u << 13,
    kWritesN = 1u << 14, kWritesM = 1u << 15, kWritesR0 = 1u << 16,       // general registers
    kWritesT = 1u << 17,
};

struct Row { const char* name; const char* pattern; const char* text; uint8_t level; uint32_t flags; };
const Row& row(Op op);                                             // row(Op::invalid) has empty strings

struct Instruction {
    uint32_t address = 0;
    uint16_t word = 0;
    Op op = Op::invalid;
    // The fields as numbers, exactly as the pattern has them. Where the pattern has three bits (DRn, XDn, a banked register) or two (FVn): the number of the pair, register or vector, so FVn is FR[4 * n].
    // In rows by SZ the four bits are there: bit 0 set names an XD pair.
    uint8_t n = 0, m = 0;
    uint16_t raw = 0;                                              // the immediate or displacement field, not extended and not scaled

    bool valid() const { return op != Op::invalid; }
    uint32_t flags() const { return row(op).flags; }
    bool is(uint32_t flag) const { return (flags() & flag) != 0; }
    int32_t simm() const { return int8_t(raw); }                   // mov, add, cmp/eq #imm
    uint32_t uimm() const { return raw; }                          // and, or, xor, tst, trapa #imm
    uint32_t displacement() const;                                 // of an addressing mode with a displacement, in bytes
    // bt, bf, bra, bsr and their delayed forms: where they go. mova, mov.w and mov.l @(disp,PC): the address they name. `pc`: the address of the instruction, or in a slot of the SH-2 the destination - 2.
    uint32_t target() const { return target_from(address); }
    uint32_t target_from(uint32_t pc) const;
    std::string text() const;                                      // "mov.l @(8,r15),r3", with the target of a branch as an address
};

// Op::invalid when the processor does not have the word. That is how the analysis notices data.
Instruction decode(uint32_t address, uint16_t word, Profile profile);

// The word of an instruction: its fields put in its pattern. For the assembler of the tests. Fields that the pattern does not have are ignored; one that does not fit gives 0xFFFF, which no processor has.
uint16_t encode(Op op, unsigned n = 0, unsigned m = 0, unsigned raw = 0);

}  // namespace nue::legacy::sh::isa
