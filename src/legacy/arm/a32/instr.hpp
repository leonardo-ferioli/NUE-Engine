// One 32-bit ARM instruction, ARM or Thumb, for the three processors. Analysis, emission and the texts of messages work on this record and never look at the word.
#pragma once
#include "nue_legacy/arm/program.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::arm::tool::a32 {

enum class Op : uint8_t {
    Undefined,
    And, Eor, Sub, Rsb, Add, Adc, Sbc, Rsc, Tst, Teq, Cmp, Cmn, Orr, Mov, Bic, Mvn,                 // in the order of the encoding
    Mul, Mla, Umull, Umlal, Smull, Smlal, Swp, Swpb,
    Ldr, Ldrb, Ldrsb, Ldrh, Ldrsh, Ldrd, Str, Strb, Strh, Strd, Ldm, Stm,
    B, Bl, Bx, Blx, BlFirst, BlSecond, BlxSecond,                                                   // the last three: halves of a Thumb bl that stand alone
    Svc, Bkpt, Mrs, Msr, Mrc, Mcr, Mrrc, Mcrr, Cdp, Ldc, Stc, Nop,
    Clz, Qadd, Qsub, Qdadd, Qdsub, Smla, Smul, Smlaw, Smulw, Smlalxy, Pld,                          // v5te
    Sxtb, Sxtb16, Sxth, Uxtb, Uxtb16, Uxth,                                                         // v6k: with rn >= 0 they add it
    Rev, Rev16, Revsh, Pkhbt, Pkhtb, Ssat, Ssat16, Usat, Usat16, Sel, Usad8, Smlad, Smlsd, Smlald, Smlsld, Smmla, Smmls, Umaal,
    ParallelAdd16, ParallelAsx, ParallelSax, ParallelSub16, ParallelAdd8, ParallelSub8,             // of the kind in `parallel`
    Ldrex, Strex, Ldrexb, Strexb, Ldrexh, Strexh, Ldrexd, Strexd, Clrex, Cps, Setend, Srs, Rfe, Yield, Wfe, Wfi, Sev,
    Vmla, Vmls, Vnmla, Vnmls, Vmul, Vnmul, Vadd, Vsub, Vdiv, Vmov, Vabs, Vneg, Vsqrt, Vcmp, Vcmpe, VcvtFloat, VcvtFromInt, VcvtToInt,
    VmovToCore, VmovFromCore, VmovPairToCore, VmovPairFromCore, Vmsr, Vmrs, Vldr, Vstr, Vldm, Vstm,
    Count
};
enum class Shift : uint8_t { None, Lsl, Lsr, Asr, Ror, Rrx };
enum class Parallel : uint8_t { S, Q, Sh, U, Uq, Uh };
inline constexpr uint32_t kAlways = 14, kUnknown = 0xFFFFFFFF;

struct Instr {
    uint32_t pc = 0, raw = 0;           // raw: for a joined Thumb bl the first half in the low 16 bits
    uint8_t size = 4;                   // 2 or 4; 4 for a joined Thumb bl
    bool thumb = false;
    Op op = Op::Undefined;
    uint8_t cond = kAlways;
    bool s = false;                     // writes the flags. Compares do without saying so. An mrc or vmrs into r15 does too, and says so: its rd is 15 and pc is not written
    int8_t rd = -1, rn = -1, rm = -1, rs = -1, rd2 = -1;        // rs: a shift by register, or the third register of a multiplication. rd2: high half of a long
                                        // multiplication, second register of ldrd, strd, ldrexd, mcrr, mrrc; ra of the multiplications that add is `rn`.
                                        // Registers that the text of an instruction does not name are here as well: rd 14 of the calls (bl, blx and their halves, whose
                                        // second one reads rn 14), rn 13 of push and pop, rn 15 of a literal
    bool has_imm = false;
    uint32_t imm = 0;                   // the second operand; the offset of a load or store (always positive, `add` tells the sign); a system call's number; what
                                        // the first half of a bl puts into lr, and what the second adds to it
    bool rotated = false;               // the immediate was rotated: a logical instruction with s takes the carry from its bit 31
    Shift shift = Shift::None;
    uint8_t amount = 0;                 // of an immediate shift, 1 to 32
    bool pre = true, add = true, writeback = false, user = false;   // user: the ^ of ldm and stm, or ldrt and its relatives
    uint16_t list = 0;                  // ldm, stm
    uint32_t target = kUnknown;         // of a branch: a key. Of a load or an addition relative to pc: the address, also when what is loaded goes to pc
    uint8_t fields = 0;                 // msr: 1 control, 2 extension, 4 status, 8 flags. cps: 1 F, 2 I, 4 A
    bool saved = false;                 // mrs, msr: the saved status register
    uint8_t cp = 0, op1 = 0, crn = 0, crm = 0, op2 = 0, crd = 0;    // crd: the coprocessor's own register of cdp, ldc, stc. cps: op1 is 0 no change, 2 enable, 3 disable
    bool x = false, y = false, round = false;                       // halves of the 16-bit multiplications, exchange of the dual ones, rounding of smmul
    uint8_t bits = 0, rotate = 0;       // ssat, usat: the width; extension: 0, 8, 16, 24
    Parallel parallel = Parallel::S;
    int8_t vd = -1, vn = -1, vm = -1;   // 0 to 31 single, 0 to 15 double
    bool wide = false;                  // double. ldc, stc: the long form
    uint8_t count = 0;                  // vldm, vstm: registers
    const char* why = nullptr;          // of Op::Undefined: which rule refused it (decode/rules.cpp), null when the processor has no such encoding at all

    // What the instructions of the ARMv6 and VFP leave open, as media.cpp and vfp.cpp fill it and format() writes it:
    //   sxtab, usada8, smlad, smlsd, smmla: rn is what is added, -1 when nothing is (sxtb, usad8, smuad, smusd, smmul)
    //   strex: rd the answer, rm what is stored (strexd: rm and the register after it), rn the address
    //   cps: has_imm and imm the mode. srs: imm the mode, rn 13. setend: imm 1 for big
    //   vcmp with zero: vm -1. vcvt between the two sizes: `wide` says that the operand vm is the double. vcvt from and to an integer: `x` it is signed, `wide` the
    //   other side is a double, `round` by the mode of FPSCR (vcvtr) and not towards zero
    //   vmov of half a double: `wide`, and `x` for the high half; its register is vn. vmov of a pair: rd, rd2 and vm (single: vm and the one after it)
    //   vldm, vstm: vd the first of `count`, imm the bytes that the base moves (4 more than the registers have in the old x form)

    uint32_t end() const { return pc + size; }
    uint32_t pc_read() const { return pc + (thumb ? 4 : 8); }       // what r15 reads as
    bool compares() const { return op >= Op::Tst && op <= Op::Cmn; }
    bool logical() const { return op == Op::And || op == Op::Eor || op == Op::Tst || op == Op::Teq || (op >= Op::Orr && op <= Op::Mvn); }
    bool data() const { return op >= Op::And && op <= Op::Mvn; }
    bool loads() const { return op >= Op::Ldr && op <= Op::Ldrd; }
    bool stores() const { return op >= Op::Str && op <= Op::Strd; }
    bool writes_pc() const;             // other than by falling to the next instruction. A system call and a call do not count
};

// `isa` is one of the 32-bit ones. What a processor does not have is Op::Undefined: evidence of data in a guess, a problem in proven code.
Instr decode_arm(uint32_t pc, uint32_t word, Isa isa);
Instr decode_thumb(uint32_t pc, uint16_t first, uint16_t second, Isa isa);         // `second`: the halfword after it, 0 when there is none
const char* op_name(Op op);
std::string format(const Instr& i);                                                 // as an assembler would write it: for comments and messages

}  // namespace nue::legacy::arm::tool::a32
