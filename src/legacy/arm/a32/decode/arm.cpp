// ARM state: from the row of the table to the record. The 16-bit multiplications are in dsp.cpp, the ARMv6 in media.cpp, coprocessors 10 and 11 in vfp.cpp, and what a
// row takes although the architecture leaves it open in rules.cpp.
#include "a32/decode/tables.hpp"
#include "a32/instr.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

uint32_t rotate(uint32_t v, uint32_t n) { n &= 31; return n ? v >> n | v << (32 - n) : v; }

void shift_immediate(Instr& i, uint32_t type, uint32_t amount) {
    i.shift = Shift(uint32_t(Shift::Lsl) + type);
    i.amount = uint8_t(amount);
    if (amount == 0) {
        if (i.shift == Shift::Lsl) i.shift = Shift::None;
        else if (i.shift == Shift::Ror) i.shift = Shift::Rrx;
        else i.amount = 32;
    }
}
void operand(Instr& i, const Row& row, uint32_t w) {            // the second operand of a data-processing instruction
    if (has_field(row, 'v') && !has_field(row, 'm')) {
        const uint32_t turn = field(row, w, 'r') * 2;
        i.has_imm = true;
        i.imm = rotate(field(row, w, 'v'), turn);
        i.rotated = turn != 0;
        return;
    }
    i.rm = int8_t(field(row, w, 'm'));
    if (has_field(row, 's')) { i.rs = int8_t(field(row, w, 's')); i.shift = Shift(uint32_t(Shift::Lsl) + field(row, w, 'r')); }
    else shift_immediate(i, field(row, w, 'r'), field(row, w, 'v'));
}
void address(Instr& i, uint32_t w) {                            // P, U, W and the base, at the same bits in all single transfers
    i.rn = int8_t(w >> 16 & 15);
    i.rd = int8_t(w >> 12 & 15);
    i.pre = w >> 24 & 1;
    i.add = w >> 23 & 1;
    i.writeback = !i.pre || (w >> 21 & 1);
    i.user = !i.pre && (w >> 21 & 1);
}
void literal(Instr& i) {                                        // a load relative to pc: where it reads
    if (i.rn == 15 && i.has_imm && i.pre && !i.writeback) i.target = i.add ? i.pc_read() + i.imm : i.pc_read() - i.imm;
}
Op data_op(uint32_t w) { return Op(uint32_t(Op::And) + (w >> 21 & 15)); }

bool coprocessor(Instr& i, ArmRow row, uint32_t w) {
    i.cp = uint8_t(w >> 8 & 15);
    i.crm = uint8_t(w & 15);
    switch (row) {
        case ArmRow::MRC: case ArmRow::MCR:
            i.op = row == ArmRow::MRC ? Op::Mrc : Op::Mcr;
            i.rd = int8_t(w >> 12 & 15);
            i.op1 = uint8_t(w >> 21 & 7);
            i.crn = uint8_t(w >> 16 & 15);
            i.op2 = uint8_t(w >> 5 & 7);
            i.s = i.op == Op::Mrc && i.rd == 15;                // r15 stands for the four flags there
            return true;
        case ArmRow::MRRC: case ArmRow::MCRR:
            i.op = row == ArmRow::MRRC ? Op::Mrrc : Op::Mcrr;
            i.rd = int8_t(w >> 12 & 15);
            i.rd2 = int8_t(w >> 16 & 15);
            i.op1 = uint8_t(w >> 4 & 15);
            return true;
        case ArmRow::CDP:
            i.op = Op::Cdp;
            i.crd = uint8_t(w >> 12 & 15);
            i.op1 = uint8_t(w >> 20 & 15);
            i.crn = uint8_t(w >> 16 & 15);
            i.op2 = uint8_t(w >> 5 & 7);
            return true;
        case ArmRow::LDC: case ArmRow::STC:
            i.op = row == ArmRow::LDC ? Op::Ldc : Op::Stc;
            i.crm = 0;
            i.crd = uint8_t(w >> 12 & 15);
            i.rn = int8_t(w >> 16 & 15);
            i.pre = w >> 24 & 1;
            i.add = w >> 23 & 1;
            i.wide = w >> 22 & 1;
            i.writeback = w >> 21 & 1;
            i.has_imm = true;
            i.imm = i.pre || i.writeback ? (w & 0xFF) * 4 : w & 0xFF;       // neither: [rn], {n}, a number for the coprocessor. rn stays
            if (i.op == Op::Ldc) literal(i);
            return i.pre || i.add || i.writeback;
        default: return false;
    }
}

bool fill(Instr& i, const Row& row, uint32_t w) {
    const ArmRow op = ArmRow(row.op);
    switch (op) {
#define DATA(x) case ArmRow::x##_imm: case ArmRow::x##_reg: case ArmRow::x##_rsr:
        DATA(AND) DATA(EOR) DATA(SUB) DATA(RSB) DATA(ADD) DATA(ADC) DATA(SBC) DATA(RSC) DATA(TST) DATA(TEQ) DATA(CMP) DATA(CMN) DATA(ORR) DATA(MOV) DATA(BIC) DATA(MVN)
#undef DATA
            i.op = data_op(w);
            i.s = w >> 20 & 1;
            if (!i.compares()) i.rd = int8_t(w >> 12 & 15);
            if (i.op != Op::Mov && i.op != Op::Mvn) i.rn = int8_t(w >> 16 & 15);
            operand(i, row, w);
            if (i.rn == 15 && i.has_imm && !i.s && (i.op == Op::Add || i.op == Op::Sub)) i.target = i.op == Op::Add ? i.pc_read() + i.imm : i.pc_read() - i.imm;     // adr
            break;
        case ArmRow::B: case ArmRow::BL:
            i.op = op == ArmRow::B ? Op::B : Op::Bl;
            if (i.op == Op::Bl) i.rd = 14;
            i.target = i.pc_read() + uint32_t(int32_t(w << 8) >> 6);
            break;
        case ArmRow::BLX_imm:
            i.op = Op::Blx;
            i.rd = 14;
            i.target = (i.pc_read() + uint32_t(int32_t(w << 8) >> 6) + (w >> 24 & 1) * 2) | 1;
            break;
        case ArmRow::BX: case ArmRow::BXJ: i.op = Op::Bx; i.rm = int8_t(w & 15); break;         // bxj: to Java bytecode, which nobody has switched on
        case ArmRow::BLX_reg: i.op = Op::Blx; i.rd = 14; i.rm = int8_t(w & 15); break;
        case ArmRow::MUL: case ArmRow::MLA:
            i.op = op == ArmRow::MUL ? Op::Mul : Op::Mla;
            i.s = w >> 20 & 1;
            i.rd = int8_t(w >> 16 & 15);
            i.rs = int8_t(w >> 8 & 15);
            i.rm = int8_t(w & 15);
            if (i.op == Op::Mla) i.rn = int8_t(w >> 12 & 15);
            break;
        case ArmRow::UMULL: case ArmRow::UMLAL: case ArmRow::SMULL: case ArmRow::SMLAL:
            i.op = Op(uint32_t(Op::Umull) + (w >> 21 & 3));
            i.s = w >> 20 & 1;
            i.rd2 = int8_t(w >> 16 & 15);
            i.rd = int8_t(w >> 12 & 15);
            i.rs = int8_t(w >> 8 & 15);
            i.rm = int8_t(w & 15);
            break;
        case ArmRow::SWP: case ArmRow::SWPB:
            i.op = op == ArmRow::SWP ? Op::Swp : Op::Swpb;
            i.rn = int8_t(w >> 16 & 15);
            i.rd = int8_t(w >> 12 & 15);
            i.rm = int8_t(w & 15);
            break;
        case ArmRow::LDR_lit: case ArmRow::LDR_imm: case ArmRow::LDRB_lit: case ArmRow::LDRB_imm: case ArmRow::STR_imm: case ArmRow::STRB_imm:
        case ArmRow::LDR_reg: case ArmRow::LDRB_reg: case ArmRow::STR_reg: case ArmRow::STRB_reg: case ArmRow::LDRT: case ArmRow::LDRBT: case ArmRow::STRT: case ArmRow::STRBT:
            address(i, w);
            i.op = w >> 20 & 1 ? (w >> 22 & 1 ? Op::Ldrb : Op::Ldr) : (w >> 22 & 1 ? Op::Strb : Op::Str);
            if (w >> 25 & 1) { i.rm = int8_t(w & 15); shift_immediate(i, w >> 5 & 3, w >> 7 & 31); }
            else { i.has_imm = true; i.imm = w & 0xFFF; }
            if (i.loads()) literal(i);
            break;
        case ArmRow::LDRH_lit: case ArmRow::LDRH_imm: case ArmRow::LDRH_reg: case ArmRow::LDRSB_lit: case ArmRow::LDRSB_imm: case ArmRow::LDRSB_reg:
        case ArmRow::LDRSH_lit: case ArmRow::LDRSH_imm: case ArmRow::LDRSH_reg: case ArmRow::STRH_imm: case ArmRow::STRH_reg:
        case ArmRow::LDRD_lit: case ArmRow::LDRD_imm: case ArmRow::LDRD_reg: case ArmRow::STRD_imm: case ArmRow::STRD_reg: {
            address(i, w);
            const uint32_t kind = w >> 5 & 3;
            if (w >> 20 & 1) i.op = kind == 1 ? Op::Ldrh : kind == 2 ? Op::Ldrsb : Op::Ldrsh;
            else i.op = kind == 1 ? Op::Strh : kind == 2 ? Op::Ldrd : Op::Strd;
            if (i.op == Op::Ldrd || i.op == Op::Strd) i.rd2 = int8_t(i.rd + 1);
            if (w >> 22 & 1) { i.has_imm = true; i.imm = (w >> 4 & 0xF0) | (w & 15); }
            else i.rm = int8_t(w & 15);
            if (i.loads()) literal(i);
            break;
        }
        case ArmRow::LDM: case ArmRow::LDMDA: case ArmRow::LDMDB: case ArmRow::LDMIB: case ArmRow::LDM_usr: case ArmRow::LDM_eret:
        case ArmRow::STM: case ArmRow::STMDA: case ArmRow::STMDB: case ArmRow::STMIB: case ArmRow::STM_usr:
            i.op = w >> 20 & 1 ? Op::Ldm : Op::Stm;
            i.rn = int8_t(w >> 16 & 15);
            i.list = uint16_t(w);
            i.pre = w >> 24 & 1;
            i.add = w >> 23 & 1;
            i.user = w >> 22 & 1;
            i.writeback = w >> 21 & 1;
            break;
        case ArmRow::SVC: i.op = Op::Svc; i.imm = w & 0xFFFFFF; break;
        case ArmRow::BKPT: i.op = Op::Bkpt; i.imm = (w >> 4 & 0xFFF0) | (w & 15); break;
        case ArmRow::MRS: case ArmRow::MRS_saved: i.op = Op::Mrs; i.rd = int8_t(w >> 12 & 15); i.saved = w >> 22 & 1; break;
        case ArmRow::MSR_imm: case ArmRow::MSR_imm_saved:
            if (!(w >> 16 & 15) && !(w >> 22 & 1)) { i.op = Op::Nop; break; }       // no field: nothing happens, and later processors have their hints there for that
            i.op = Op::Msr;
            i.fields = uint8_t(w >> 16 & 15);
            i.saved = w >> 22 & 1;
            i.has_imm = true;
            i.imm = rotate(w & 0xFF, (w >> 8 & 15) * 2);
            break;
        case ArmRow::MSR_reg: case ArmRow::MSR_reg_saved: i.op = Op::Msr; i.fields = uint8_t(w >> 16 & 15); i.saved = w >> 22 & 1; i.rm = int8_t(w & 15); break;
        case ArmRow::NOP: i.op = Op::Nop; break;
        case ArmRow::PLD_imm: case ArmRow::PLD_reg:
            if (!(w >> 22 & 1)) return false;                                       // pldw came later
            i.op = Op::Pld;
            i.rn = int8_t(w >> 16 & 15);
            i.add = w >> 23 & 1;
            if (w >> 25 & 1) { i.rm = int8_t(w & 15); shift_immediate(i, w >> 5 & 3, w >> 7 & 31); }
            else { i.has_imm = true; i.imm = w & 0xFFF; }
            literal(i);
            break;
        case ArmRow::CLZ: i.op = Op::Clz; i.rd = int8_t(w >> 12 & 15); i.rm = int8_t(w & 15); break;
        case ArmRow::MCR: case ArmRow::MRC: case ArmRow::MCRR: case ArmRow::MRRC: case ArmRow::CDP: case ArmRow::LDC: case ArmRow::STC: return coprocessor(i, op, w);
        default: return decode_dsp(i, op, w) || decode_media(i, op, w);
    }
    return true;
}

}  // namespace

Instr decode_arm(uint32_t pc, uint32_t w, Isa isa) {
    Instr i;
    i.pc = pc;
    i.raw = w;
    const uint32_t cond = w >> 28;
    i.cond = uint8_t(cond == 15 ? kAlways : cond);
    if (isa != Isa::V4T && isa != Isa::V5TE && cond != 15 && (w >> 25 & 7) >= 6 && (w >> 24 & 15) != 15 && (w >> 9 & 7) == 5) {        // coprocessors 10 and 11
        const Row* const vfp = vfp_table().find(w, Since::V6);
        return vfp && decode_vfp(i, VfpRow(vfp->op), w) ? i : undefined(i, i.why);
    }
    const Row* const row = arm_table().find(w, isa == Isa::V4T ? Since::V4 : isa == Isa::V5TE ? Since::V5 : Since::V6);
    // Condition 15 is "never" on the ARMv4, where nothing is written with it, and a space of its own from the ARMv5 on: only the rows that begin with it belong there.
    if (!row || (cond == 15 && row->pattern[0] != '1') || !fill(i, *row, w)) return undefined(i, i.why);
    const char* const why = refused(i, isa);
    return why ? undefined(i, why) : i;
}

}  // namespace nue::legacy::arm::tool::a32
