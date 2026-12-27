// What the tables take and the architecture does not define. ARM's manual calls most of it UNPREDICTABLE. It is refused where no answer is the right one, or where pc
// stands for a value that nobody wants from it: in a guess that is evidence of data, and in proven code somebody has to look. What the processors do all the same way,
// although the manual does not promise it, is decoded: README.md has the list.
#include "a32/decode/tables.hpp"

namespace nue::legacy::arm::tool::a32 {

Instr undefined(const Instr& i, const char* why) {
    Instr u;
    u.pc = i.pc;
    u.raw = i.raw;
    u.size = i.size;
    u.thumb = i.thumb;
    u.why = why;
    return u;
}

const char* refused(const Instr& i, Isa isa) {
    const bool rd = i.rd == 15, rn = i.rn == 15, rm = i.rm == 15, rs = i.rs == 15, rd2 = i.rd2 == 15;
    if (i.data()) {
        if (rs) return "a shift by pc";
        if (i.thumb && rn && i.op == Op::Cmp) return "a comparison of pc in Thumb state";
        if (i.thumb && rd && rm && i.op == Op::Add) return "pc added to itself";
        return nullptr;
    }
    if (i.loads() || i.stores()) {
        const bool word = i.op == Op::Ldr || i.op == Op::Str, byte = i.op == Op::Ldrb || i.op == Op::Strb, pair = i.op == Op::Ldrd || i.op == Op::Strd;
        if (rn && i.writeback) return "a transfer that moves pc as its base";
        if (rm) return "pc as an offset";
        if (pair && (i.rd & 1)) return "a pair that begins with an odd register";
        if (pair && rd2) return "a pair of lr and pc";
        if (i.user && !word && !byte) return "a halfword or a pair as user mode: the ARMv6T2 brought that";
        if (rd && (!word || i.user)) return "pc as a byte, as a halfword or as user mode";
        return nullptr;
    }
    switch (i.op) {
        case Op::Ldm: case Op::Stm:
            if (!i.list) return "a block of no registers";                              // the ARM7 moves pc and 64 bytes, the ARM9 nothing and 64 bytes
            return rn ? "a block at pc" : nullptr;
        case Op::Mul: case Op::Mla: case Op::Smla: case Op::Smul: case Op::Smlaw: case Op::Smulw:
        case Op::Umull: case Op::Umlal: case Op::Smull: case Op::Smlal: case Op::Smlalxy:
            if (rd || rn || rm || rs || rd2) return "a multiplication with pc";
            return i.rd == i.rd2 ? "a product with both halves in one register" : nullptr;
        case Op::Qadd: case Op::Qsub: case Op::Qdadd: case Op::Qdsub: return rd || rn || rm ? "saturation of pc" : nullptr;
        case Op::Clz: return rd || rm ? "clz of pc" : nullptr;
        case Op::Swp: case Op::Swpb: return rd || rn || rm ? "an exchange with pc" : nullptr;
        case Op::Bx: return rm && i.thumb && (i.pc & 2) ? "bx pc from an address that is no multiple of 4" : nullptr;
        case Op::Blx: return rm ? "a call of pc" : nullptr;
        case Op::Bkpt: return i.cond != kAlways ? "bkpt with a condition" : nullptr;
        case Op::Mrs: return rd ? "the status register into pc" : nullptr;
        case Op::Msr:
            if (rm) return "pc into the status register";
            return i.fields ? nullptr : "msr that names no field";
        case Op::Pld: return rm ? "pc as an offset" : nullptr;
        case Op::Mrc: case Op::Mcr: case Op::Mrrc: case Op::Mcrr: case Op::Cdp: case Op::Ldc: case Op::Stc:
            if (isa == Isa::V4T) return "a coprocessor: the ARM7TDMI has none";
            if (i.cp < 14) return "a coprocessor that these processors do not have";    // 15 is the system's, 14 the debugger's. 10 and 11 of the ARM11: vfp.cpp
            if ((i.op == Op::Mcr && rd) || ((i.op == Op::Mcrr || i.op == Op::Mrrc) && (rd || rd2))) return "pc as a value for a coprocessor";
            if (i.op == Op::Mrrc && i.rd == i.rd2) return "two words of a coprocessor into one register";
            if ((i.op == Op::Ldc || i.op == Op::Stc) && rn && i.writeback) return "a transfer that moves pc as its base";
            return nullptr;
        default: return nullptr;
    }
}

}  // namespace nue::legacy::arm::tool::a32
