// One instruction of a vector unit, taken apart: the record that the interpreter (vu.hpp) and the translator of whole programs (ps2/vu_recomp) work with.
//
// An instruction has 64 bits and is two that run in the same cycle. The upper word calculates with four lanes; the lower word, which comes first in memory, loads and stores, counts, branches, divides and talks to the
// rest of the console. Both read their registers before either of them writes. The five highest bits of the upper word are for the pair: I (the lower word is a number for the register I), E (the program ends after the
// next instruction), M, D and T.
//
//   const vu::Instruction i = vu::decode(lower_word, upper_word);
//   if (i.upper == vu::Upper::madd) ... i.dest, i.fd, i.fs, and i.operand says what i.ft means
//
// Lanes are a number of four bits everywhere: 8 x, 4 y, 2 z, 1 w.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace nue::legacy::ps2::vu {

enum class Upper : uint8_t {
    nop,
    add, sub, mul, madd, msub,                                   // to fd, or to the accumulator (to_acc)
    opmula, opmsub,                                              // the two halves of a cross product
    maximum, minimum,                                            // MAX, MINI
    absolute, to_int, from_int,                                  // ABS, FTOI, ITOF
    clip,
    unknown
};
// What stands second in sums, products, MAX and MINI: a register, one lane of a register in all four places, Q or I
enum class Operand : uint8_t { vector, lane, q, i };

enum class Lower : uint8_t {
    nop,
    load_i,                                                      // the I bit: lower_word is the number
    lq, sq, lqi, lqd, sqi, sqd,
    ilw, isw, ilwr, iswr,
    iaddiu, isubiu, iaddi, iadd, isub, iand, ior,
    fceq, fcset, fcand, fcor, fcget,                             // the clip flags
    fseq, fsset, fsand, fsor,                                    // status
    fmeq, fmand, fmor,                                           // MAC
    b, bal, jr, jalr, ibeq, ibne, ibltz, ibgtz, iblez, ibgez,
    move, mr32, mtir, mfir,
    rnext, rget, rinit, rxor,
    div, sqrt, rsqrt, waitq,
    xitop,
    xtop, xgkick,                                                // these and the rest: only unit 1 has them
    mfp, waitp, esadd, ersadd, eleng, erleng, eatanxy, eatanxz, esum, esqrt, ersqrt, ercpr, esin, eatan, eexp,
    unknown
};

// Registers, with their lanes
struct RegisterSet {
    uint64_t vf[2] = {};                                         // vf0 to vf15, vf16 to vf31: the four bits of a register's lanes from bit 4 * (n % 16) on. vf0 is never in a set
    uint32_t vi = 0;                                             // bit n; vi0 never

    constexpr void add_vf(unsigned n, unsigned lanes) { if (n) vf[n >> 4] |= uint64_t(lanes) << 4 * (n & 15); }
    constexpr void add_vi(unsigned n) { if (n) vi |= 1u << n; }
    constexpr unsigned lanes(unsigned n) const { return unsigned(vf[n >> 4] >> 4 * (n & 15) & 15); }
    constexpr bool meets(const RegisterSet& other) const { return ((vf[0] & other.vf[0]) | (vf[1] & other.vf[1]) | (vi & other.vi)) != 0; }
};

inline constexpr uint32_t kUpperNop = 0x000002FF, kLowerNop = 0x8000033C;

struct Instruction {
    uint32_t lower_word = 0, upper_word = 0;

    // ---- the upper half
    Upper upper = Upper::nop;
    Operand operand = Operand::vector;
    bool to_acc = false;
    uint8_t dest = 0;                                            // the lanes it writes, and whose flags it leaves
    uint8_t fd = 0, fs = 0, ft = 0;                              // fd: the register it writes, also for ABS, FTOI and ITOF
    uint8_t lane = 0;                                            // of ft, for Operand::lane: 0 x .. 3 w
    uint8_t places = 0;                                          // FTOI, ITOF: 0, 4, 12 or 15 binary places

    // ---- the lower half: the fields as they stand in the word. What is what follows the assembler: LQ ft, imm(is); SQ fs, imm(it); IADD id, is, it. Numbers of integer registers are already cut to four bits
    Lower lower = Lower::nop;
    uint8_t lower_dest = 0;
    uint8_t lt = 0, ls = 0, ld = 0;                              // bits 16 to 20, 11 to 15, 6 to 10
    uint8_t fsf = 0, ftf = 0;                                    // one lane of ls, of lt: 0 x .. 3 w
    int32_t immediate = 0;                                       // with its sign where it has one: quadwords for loads and stores, instructions for branches

    // ---- the pair
    bool end = false, release = false, debug = false, halt = false;       // E, M, D, T
    bool conflict = false;                                       // the lower half reads or writes the register that the upper half writes. It reads the old value, and of two results the upper one stays

    // ---- what the pipelines ask (timing.hpp)
    RegisterSet reads;                                           // of both halves: the pair waits until these are there
    RegisterSet writes;                                          // of both halves: there after four cycles. Integer registers only when they are loaded; calculated ones are there for the next instruction
    uint8_t vi_written = 0;                                      // the integer register that the lower half writes, or 0
    bool vi_late = false;                                        // and a branch directly after it does not see the new value yet
    uint8_t q_cycles = 0, p_cycles = 0;                          // it starts the divider, or the unit for elementary functions
    bool waits_q = false, waits_p = false;                       // the pair waits for the one before: both of WAITQ and of a division
    bool fmac = false;                                           // it goes through the long pipeline: at the end of a program its last four cycles count
};

Instruction decode(uint32_t lower_word, uint32_t upper_word);
inline Instruction decode(const uint8_t* code) {                 // eight bytes of code memory
    uint32_t words[2];
    std::memcpy(words, code, 8);
    return decode(words[0], words[1]);
}

constexpr bool is_branch(Lower op) { return op >= Lower::b && op <= Lower::ibgez; }
constexpr bool is_conditional(Lower op) { return op >= Lower::ibeq && op <= Lower::ibgez; }
constexpr bool is_register_jump(Lower op) { return op == Lower::jr || op == Lower::jalr; }
constexpr bool is_link(Lower op) { return op == Lower::bal || op == Lower::jalr; }
constexpr bool only_unit1(Lower op) { return op >= Lower::xtop && op <= Lower::eexp; }

// Where a branch at byte address `address` goes (not JR and JALR, which take it from a register). Code memory begins again after its last byte.
constexpr uint32_t branch_target(const Instruction& i, uint32_t address, uint32_t code_bytes) { return (address + 8 + uint32_t(i.immediate) * 8) & (code_bytes - 1); }

const char* name(Upper op);
const char* name(Lower op);
// "maddax.xyz ACC, vf1, vf2x | lq.xyzw vf4, 3(vi5)", with [E] and the other bits before it: for messages and for the comments of translated programs
std::string text(const Instruction& i, uint32_t address);

}  // namespace nue::legacy::ps2::vu
