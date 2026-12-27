// Coprocessors 10 and 11 of the ARM11: VFPv2, single and double. What later processors have in the same space (constants in vmov, fused multiplications, fixed point,
// registers above d15) is not there, and a word that asks for it is refused with a reason, because rules.cpp does not look at these records.
#include "a32/decode/tables.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

void refuse(Instr& i, bool wrong, const char* why) { if (wrong && !i.why) i.why = why; }

// A register is four bits and one more: of a single one the lowest of its number, of a double one the highest, which the ARM11 has no register for.
int8_t number(Instr& i, uint32_t four, uint32_t one, bool wide) {
    if (!wide) return int8_t(four << 1 | one);
    refuse(i, one, "a double register above d15");
    return int8_t(four);
}
int8_t vd(Instr& i, uint32_t w, bool wide) { return number(i, w >> 12 & 15, w >> 22 & 1, wide); }
int8_t vn(Instr& i, uint32_t w, bool wide) { return number(i, w >> 16 & 15, w >> 7 & 1, wide); }
int8_t vm(Instr& i, uint32_t w, bool wide) { return number(i, w & 15, w >> 5 & 1, wide); }

bool arithmetic(Instr& i, VfpRow row, uint32_t w) {
    i.wide = w >> 8 & 1;
    const auto three = [&](Op op) { i.op = op; i.vd = vd(i, w, i.wide); i.vn = vn(i, w, i.wide); i.vm = vm(i, w, i.wide); return true; };
    const auto two = [&](Op op) { i.op = op; i.vd = vd(i, w, i.wide); i.vm = vm(i, w, i.wide); return true; };
    switch (row) {
        case VfpRow::VMLA: return three(Op::Vmla);
        case VfpRow::VMLS: return three(Op::Vmls);
        case VfpRow::VNMLA: return three(Op::Vnmla);
        case VfpRow::VNMLS: return three(Op::Vnmls);
        case VfpRow::VMUL: return three(Op::Vmul);
        case VfpRow::VNMUL: return three(Op::Vnmul);
        case VfpRow::VADD: return three(Op::Vadd);
        case VfpRow::VSUB: return three(Op::Vsub);
        case VfpRow::VDIV: return three(Op::Vdiv);
        case VfpRow::VMOV_reg: return two(Op::Vmov);
        case VfpRow::VABS: return two(Op::Vabs);
        case VfpRow::VNEG: return two(Op::Vneg);
        case VfpRow::VSQRT: return two(Op::Vsqrt);
        case VfpRow::VCMP: return two(w >> 7 & 1 ? Op::Vcmpe : Op::Vcmp);
        case VfpRow::VCMP_zero: i.op = w >> 7 & 1 ? Op::Vcmpe : Op::Vcmp; i.vd = vd(i, w, i.wide); return true;
        // Between the sizes: `wide` is the operand's. An integer stands in a single register.
        case VfpRow::VCVT_f_to_f: i.op = Op::VcvtFloat; i.vd = vd(i, w, !i.wide); i.vm = vm(i, w, i.wide); return true;
        case VfpRow::VCVT_from_int: i.op = Op::VcvtFromInt; i.x = w >> 7 & 1; i.vd = vd(i, w, i.wide); i.vm = vm(i, w, false); return true;
        case VfpRow::VCVT_to_u32: case VfpRow::VCVT_to_s32:
            i.op = Op::VcvtToInt;
            i.x = row == VfpRow::VCVT_to_s32;
            i.round = !(w >> 7 & 1);
            i.vd = vd(i, w, false);
            i.vm = vm(i, w, i.wide);
            return true;
        default: i.wide = false; return false;
    }
}

const char* const kCorePc = "pc in a transfer between the processor and VFP";

bool transfer(Instr& i, VfpRow row, uint32_t w) {
    const bool to_core = w >> 20 & 1, wide = w >> 8 & 1;
    switch (row) {
        // One word: a single register, or half of a double one. The table gives the upper halves (fmdhr, fmrdh) to a later processor: VFP.md
        case VfpRow::VMOV_u32_f64: case VfpRow::VMOV_f64_u32: case VfpRow::VMOV_u32_f32: case VfpRow::VMOV_f32_u32: case VfpRow::VMOV_from_i32: case VfpRow::VMOV_to_i32:
            i.op = to_core ? Op::VmovToCore : Op::VmovFromCore;
            i.rd = int8_t(w >> 12 & 15);
            i.wide = wide;
            i.x = w >> 21 & 1;
            i.vn = vn(i, w, wide);
            refuse(i, i.rd == 15, kCorePc);
            return true;
        case VfpRow::VMOV_2u32_2f32: case VfpRow::VMOV_2f32_2u32: case VfpRow::VMOV_2u32_f64: case VfpRow::VMOV_f64_2u32:
            i.op = to_core ? Op::VmovPairToCore : Op::VmovPairFromCore;
            i.rd = int8_t(w >> 12 & 15);
            i.rd2 = int8_t(w >> 16 & 15);
            i.wide = wide;
            i.vm = vm(i, w, wide);
            refuse(i, i.rd == 15 || i.rd2 == 15, kCorePc);
            refuse(i, to_core && i.rd == i.rd2, "two words of VFP into one register");
            refuse(i, !wide && i.vm == 31, "a pair that begins with s31");
            return true;
        case VfpRow::VMSR:
            i.op = Op::Vmsr;
            i.rd = int8_t(w >> 12 & 15);
            refuse(i, i.rd == 15, kCorePc);
            return true;
        case VfpRow::VMRS:                                      // into r15: the four flags, and no jump
            i.op = Op::Vmrs;
            i.rd = int8_t(w >> 12 & 15);
            i.s = i.rd == 15;
            return true;
        default: return false;
    }
}

bool memory(Instr& i, VfpRow row, uint32_t w) {
    bool one = false;
    switch (row) {
        case VfpRow::VLDR: case VfpRow::VSTR: one = true; break;
        case VfpRow::VPUSH: case VfpRow::VPOP: case VfpRow::VSTM_a1: case VfpRow::VSTM_a2: case VfpRow::VLDM_a1: case VfpRow::VLDM_a2: break;
        default: return false;
    }
    const bool load = w >> 20 & 1;
    const uint32_t words = w & 0xFF;
    i.wide = w >> 8 & 1;
    i.vd = vd(i, w, i.wide);
    i.rn = int8_t(w >> 16 & 15);
    i.has_imm = true;
    i.imm = words * 4;
    i.pre = w >> 24 & 1;
    i.add = w >> 23 & 1;
    i.writeback = w >> 21 & 1;
    if (one) {
        i.op = load ? Op::Vldr : Op::Vstr;
        if (load && i.rn == 15) i.target = i.add ? i.pc_read() + i.imm : i.pc_read() - i.imm;        // a literal
        return true;
    }
    i.op = load ? Op::Vldm : Op::Vstm;
    // An odd number of words with double registers is the form of the first VFP (fldmx, fstmx), for registers of any content: a word more, which nobody reads.
    i.count = uint8_t(i.wide ? words / 2 : words);
    refuse(i, i.pre == i.add, "a block of VFP registers that goes neither up nor down");
    refuse(i, !i.count, "a block of no registers");
    refuse(i, uint32_t(i.vd) + (i.wide ? words / 2 : words) > (i.wide ? 16u : 32u), "a block that goes on after the last register");
    refuse(i, i.rn == 15 && i.writeback, "a transfer that moves pc as its base");
    return true;
}

}  // namespace

bool decode_vfp(Instr& i, VfpRow row, uint32_t w) { return (arithmetic(i, row, w) || transfer(i, row, w) || memory(i, row, w)) && !i.why; }

}  // namespace nue::legacy::arm::tool::a32
