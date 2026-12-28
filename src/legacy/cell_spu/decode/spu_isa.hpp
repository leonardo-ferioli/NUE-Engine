// The instructions of the SPU as data: decoding a word, making one, writing it as text. The interpreter, the recompiler and the assembler of the tests share it.
//
//   Insn n = decode(word);          n.op == Op::ai, n.rt, n.ra, n.imm: fields, and the number as the instruction means it
//   encode(n)                       the same word again, for every word that is an instruction
//   encode(Op::ai, {3, 4, -16})     operands in the order the assembler writes them: ai $3, $4, -16
#pragma once
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>

namespace nue::legacy::cell_spu::isa {

enum class Op : uint8_t {
    illegal,
#define SPU_OP(op, function, name, format, opcode, shape) op,
#include "ops.inc"
    count,
};
inline constexpr size_t kOps = size_t(Op::count);

// HB: the hints with a place for the branch and one for its target. hbr is an RR.
enum class Format : uint8_t { RR, RRR, RI7, RI8, RI10, RI16, RI18, HB };

// What the operands are. T, A, B, C are registers; the first letters of a shape are the arguments of the assembler.
enum class Shape : uint8_t {
    None,
    // rt = function(...)
    TAB,                // (ra, rb)
    TABT,               // (ra, rb, rt): rt goes in and comes out
    TABC,               // (ra, rb, rc)
    TA,                 // (ra)
    TAI,                // (ra, imm), imm with a sign, 10 bits
    TAO,                // (ra, imm), written imm($ra)
    TAN,                // (ra, imm), a count of 7 bits
    TAM,                // (ra, imm), a count that is negated: the assembler writes -5 for a shift right by 5
    TAF, TAS,           // (ra, imm), the 8 bits of csflt and cuflt, of cflts and cfltu. The assembler writes 155 less them, 173 less them
    TI, TU,             // (imm), with a sign, without
    TTU,                // (rt, imm)
    TABX, TABTX, TAX,   // the same with FPSCR behind them: (ra, rb, fpscr), (ra, rb, rt, fpscr), (ra, fpscr)
    // what the interpreter and the recompiler do themselves
    FR, FW,             // rt = fscrrd(fpscr); fscrwr(fpscr, ra)
    LD, LX, LA, LR,     // load: imm + ra, ra + rb, imm, imm + pc
    SD, SX, SA, SR,     // store
    HAB, HAI,           // halt when function(ra, rb) or function(ra, imm)
    BR, BA, BRL, BAL,   // to imm + pc, to imm, and with a link in rt
    BRC,                // to imm + pc when function(rt)
    BI, BIL, IR, BIC,   // to ra; to ra with a link in rt; to SRR0; to ra when function(rt). E and D count
    HI, HA, HR,         // hints: the target in ra, imm, imm + pc
    ST, STD,            // stop with imm, stopd
    NO,                 // nothing to compute: nop, lnop, sync, dsync
    MF, MT,             // a special register, whose number is in ra
    CR, CW,             // a channel, whose number is in ra: rdch and rchcnt, wrch
};

enum Uses : uint16_t {
    kReadsA = 1, kReadsB = 2, kReadsC = 4, kReadsT = 8, kWritesT = 16,
    kLoads = 32, kStores = 64,
    kBranches = 128,    // may go somewhere else than to the next instruction
    kAlways = 256,      // never goes on to the next instruction. stop is not one: it goes on when the host lets it
    kIndirect = 512,    // the target is in a register
    kLinks = 1024,      // leaves the address after it in rt
    kFpscr = 2048,      // reads or writes FPSCR
};

// Leaves flags of single precision in FPSCR. That is not among the uses, and not in the shape: the function has a second form for it, with FPSCR behind its other arguments
// (ops/float_flags.h), and the first one is right for every program without an fscrrd.
constexpr bool notes(Op op) {
    switch (op) {
        case Op::fa: case Op::fs: case Op::fm: case Op::fma: case Op::fms: case Op::fnms: case Op::fi: case Op::csflt: case Op::cuflt: case Op::frest: case Op::frsqest: return true;
        default: return false;
    }
}

struct Info { const char* name; Format format; uint16_t opcode; Shape shape; uint16_t uses; };
const Info& info(Op op);                            // of Op::illegal: no name, no uses

inline constexpr uint8_t kEnable = 0x10, kDisable = 0x20;       // E and D in the place of rb, in the branches to a register
struct Insn {
    Op op = Op::illegal;
    uint8_t rt = 0, ra = 0, rb = 0, rc = 0;         // the fields, also where the instruction has no use for them. rt of an RRR is its result, rc its third operand
    int16_t hint = 0;                               // hbra, hbrr, hbr: how far away the branch is, in bytes
    int32_t imm = 0;                                // the number, with its sign, in bytes where it is an address: see Shape. stop: its code
    uint32_t word = 0;

    bool enables() const { return rb & kEnable; }   // for the shapes BI, BIL, BIC, IR
    bool disables() const { return rb & kDisable; }
};

Insn decode(uint32_t word);
uint32_t encode(const Insn& insn);                  // its fields; `word` is not looked at. 0 for Op::illegal
// Nothing when there are too few or too many operands, or one does not fit. `bits`: kEnable, kDisable.
std::optional<uint32_t> encode(Op op, std::span<const int32_t> operands, uint8_t bits = 0);
inline std::optional<uint32_t> encode(Op op, std::initializer_list<int32_t> operands, uint8_t bits = 0) { return encode(op, std::span(operands.begin(), operands.size()), bits); }

// Where a branch, a load or a store with an address of its own goes: shapes BR, BA, BRL, BAL, BRC, LA, LR, SA, SR, HA, HR. Not cut to a quadword.
uint32_t target(const Insn& insn, uint32_t pc);

// As the assembler writes it: "ai $3, $4, -16", "brnz $3, 0x00120", "bie $2". ".long 0x..." for what is no instruction.
std::string text(const Insn& insn, uint32_t pc);

}  // namespace nue::legacy::cell_spu::isa
