// Thumb state, as the ARM instruction that does the same. A bl whose two halves are together is one instruction of 4 bytes; a half that stands alone is an instruction too:
// the first is a constant for lr, the second a call relative to it.
#include "a32/decode/tables.hpp"
#include "a32/instr.hpp"

namespace nue::legacy::arm::tool::a32 {

Instr decode_thumb(uint32_t pc, uint16_t h, uint16_t second, Isa isa) {
    Instr i;
    i.pc = pc;
    i.raw = h;
    i.size = 2;
    i.thumb = true;
    const Row* const row = thumb_table().find(h, isa == Isa::V4T ? Since::V4 : isa == Isa::V5TE ? Since::V5 : Since::V6);
    if (!row) return undefined(i);
    const auto low = [&](uint32_t at) { return int8_t(h >> at & 7); };
    const auto data = [&](Op op, bool s, int8_t rd, int8_t rn, int8_t rm) { i.op = op; i.s = s; i.rd = rd; i.rn = rn; i.rm = rm; };
    const auto with = [&](uint32_t v) { i.has_imm = true; i.imm = v; };
    const auto by_immediate = [&](Shift s, uint32_t n) { i.shift = n || s != Shift::Lsl ? s : Shift::None; i.amount = uint8_t(n ? n : s == Shift::Lsl ? 0 : 32); };
    const auto transfer = [&](Op op, int8_t rn) { i.op = op; i.rd = low(0); i.rn = rn; };
    switch (ThumbRow(row->op)) {
        case ThumbRow::LSL_imm: data(Op::Mov, true, low(0), -1, low(3)); by_immediate(Shift::Lsl, h >> 6 & 31); break;
        case ThumbRow::LSR_imm: data(Op::Mov, true, low(0), -1, low(3)); by_immediate(Shift::Lsr, h >> 6 & 31); break;
        case ThumbRow::ASR_imm: data(Op::Mov, true, low(0), -1, low(3)); by_immediate(Shift::Asr, h >> 6 & 31); break;
        case ThumbRow::ADD_reg_t1: data(Op::Add, true, low(0), low(3), low(6)); break;
        case ThumbRow::SUB_reg: data(Op::Sub, true, low(0), low(3), low(6)); break;
        case ThumbRow::ADD_imm_t1: data(Op::Add, true, low(0), low(3), -1); with(h >> 6 & 7); break;
        case ThumbRow::SUB_imm_t1: data(Op::Sub, true, low(0), low(3), -1); with(h >> 6 & 7); break;
        case ThumbRow::MOV_imm: data(Op::Mov, true, low(8), -1, -1); with(h & 0xFF); break;
        case ThumbRow::CMP_imm: data(Op::Cmp, true, -1, low(8), -1); with(h & 0xFF); break;
        case ThumbRow::ADD_imm_t2: data(Op::Add, true, low(8), low(8), -1); with(h & 0xFF); break;
        case ThumbRow::SUB_imm_t2: data(Op::Sub, true, low(8), low(8), -1); with(h & 0xFF); break;
        case ThumbRow::AND_reg: data(Op::And, true, low(0), low(0), low(3)); break;
        case ThumbRow::EOR_reg: data(Op::Eor, true, low(0), low(0), low(3)); break;
        case ThumbRow::LSL_reg: data(Op::Mov, true, low(0), -1, low(0)); i.rs = low(3); i.shift = Shift::Lsl; break;
        case ThumbRow::LSR_reg: data(Op::Mov, true, low(0), -1, low(0)); i.rs = low(3); i.shift = Shift::Lsr; break;
        case ThumbRow::ASR_reg: data(Op::Mov, true, low(0), -1, low(0)); i.rs = low(3); i.shift = Shift::Asr; break;
        case ThumbRow::ROR_reg: data(Op::Mov, true, low(0), -1, low(0)); i.rs = low(3); i.shift = Shift::Ror; break;
        case ThumbRow::ADC_reg: data(Op::Adc, true, low(0), low(0), low(3)); break;
        case ThumbRow::SBC_reg: data(Op::Sbc, true, low(0), low(0), low(3)); break;
        case ThumbRow::TST_reg: data(Op::Tst, true, -1, low(0), low(3)); break;
        case ThumbRow::RSB_imm: data(Op::Rsb, true, low(0), low(3), -1); with(0); break;
        case ThumbRow::CMP_reg_t1: data(Op::Cmp, true, -1, low(0), low(3)); break;
        case ThumbRow::CMN_reg: data(Op::Cmn, true, -1, low(0), low(3)); break;
        case ThumbRow::ORR_reg: data(Op::Orr, true, low(0), low(0), low(3)); break;
        case ThumbRow::MUL_reg: i.op = Op::Mul; i.s = true; i.rd = low(0); i.rm = low(0); i.rs = low(3); break;
        case ThumbRow::BIC_reg: data(Op::Bic, true, low(0), low(0), low(3)); break;
        case ThumbRow::MVN_reg: data(Op::Mvn, true, low(0), -1, low(3)); break;
        case ThumbRow::ADD_reg_t2: { const int8_t d = int8_t((h & 7) | (h >> 4 & 8)); data(Op::Add, false, d, d, int8_t(h >> 3 & 15)); break; }
        case ThumbRow::CMP_reg_t2: data(Op::Cmp, true, -1, int8_t((h & 7) | (h >> 4 & 8)), int8_t(h >> 3 & 15)); break;
        case ThumbRow::MOV_reg: data(Op::Mov, false, int8_t((h & 7) | (h >> 4 & 8)), -1, int8_t(h >> 3 & 15)); break;
        case ThumbRow::LDR_literal: i.op = Op::Ldr; i.rd = low(8); i.rn = 15; with((h & 0xFF) * 4); i.target = ((pc + 4) & ~3u) + i.imm; break;
        case ThumbRow::STR_reg: transfer(Op::Str, low(3)); i.rm = low(6); break;
        case ThumbRow::STRH_reg: transfer(Op::Strh, low(3)); i.rm = low(6); break;
        case ThumbRow::STRB_reg: transfer(Op::Strb, low(3)); i.rm = low(6); break;
        case ThumbRow::LDRSB_reg: transfer(Op::Ldrsb, low(3)); i.rm = low(6); break;
        case ThumbRow::LDR_reg: transfer(Op::Ldr, low(3)); i.rm = low(6); break;
        case ThumbRow::LDRH_reg: transfer(Op::Ldrh, low(3)); i.rm = low(6); break;
        case ThumbRow::LDRB_reg: transfer(Op::Ldrb, low(3)); i.rm = low(6); break;
        case ThumbRow::LDRSH_reg: transfer(Op::Ldrsh, low(3)); i.rm = low(6); break;
        case ThumbRow::STR_imm_t1: transfer(Op::Str, low(3)); with((h >> 6 & 31) * 4); break;
        case ThumbRow::LDR_imm_t1: transfer(Op::Ldr, low(3)); with((h >> 6 & 31) * 4); break;
        case ThumbRow::STRB_imm: transfer(Op::Strb, low(3)); with(h >> 6 & 31); break;
        case ThumbRow::LDRB_imm: transfer(Op::Ldrb, low(3)); with(h >> 6 & 31); break;
        case ThumbRow::STRH_imm: transfer(Op::Strh, low(3)); with((h >> 6 & 31) * 2); break;
        case ThumbRow::LDRH_imm: transfer(Op::Ldrh, low(3)); with((h >> 6 & 31) * 2); break;
        case ThumbRow::STR_imm_t2: i.op = Op::Str; i.rd = low(8); i.rn = 13; with((h & 0xFF) * 4); break;
        case ThumbRow::LDR_imm_t2: i.op = Op::Ldr; i.rd = low(8); i.rn = 13; with((h & 0xFF) * 4); break;
        case ThumbRow::ADR: data(Op::Add, false, low(8), 15, -1); with((h & 0xFF) * 4); i.target = ((pc + 4) & ~3u) + i.imm; break;
        case ThumbRow::ADD_sp_t1: data(Op::Add, false, low(8), 13, -1); with((h & 0xFF) * 4); break;
        case ThumbRow::ADD_sp_t2: data(Op::Add, false, 13, 13, -1); with((h & 0x7F) * 4); break;
        case ThumbRow::SUB_sp: data(Op::Sub, false, 13, 13, -1); with((h & 0x7F) * 4); break;
        case ThumbRow::PUSH: i.op = Op::Stm; i.rn = 13; i.writeback = true; i.pre = true; i.add = false; i.list = uint16_t((h & 0xFF) | (h & 0x100 ? 1u << 14 : 0)); break;
        case ThumbRow::POP: i.op = Op::Ldm; i.rn = 13; i.writeback = true; i.pre = false; i.add = true; i.list = uint16_t((h & 0xFF) | (h & 0x100 ? 1u << 15 : 0)); break;
        case ThumbRow::STMIA: i.op = Op::Stm; i.rn = low(8); i.writeback = true; i.pre = false; i.list = uint16_t(h & 0xFF); break;
        case ThumbRow::LDMIA: i.op = Op::Ldm; i.rn = low(8); i.pre = false; i.list = uint16_t(h & 0xFF); i.writeback = !(i.list >> i.rn & 1); break;
        case ThumbRow::BX: i.op = Op::Bx; i.rm = int8_t(h >> 3 & 15); break;
        case ThumbRow::BLX_reg: i.op = Op::Blx; i.rd = 14; i.rm = int8_t(h >> 3 & 15); break;
        case ThumbRow::SVC: i.op = Op::Svc; i.imm = h & 0xFF; break;
        case ThumbRow::BKPT: i.op = Op::Bkpt; i.imm = h & 0xFF; break;
        case ThumbRow::B_t1: i.op = Op::B; i.cond = uint8_t(h >> 8 & 15); i.target = (pc + 4 + uint32_t(int32_t(int8_t(h)) * 2)) | 1; break;
        case ThumbRow::B_t2: i.op = Op::B; i.target = (pc + 4 + uint32_t(int32_t(uint32_t(h) << 21) >> 20)) | 1; break;
        case ThumbRow::BL_first: {
            const uint32_t high = uint32_t(int32_t(uint32_t(h) << 21) >> 9);
            i.rd = 14;
            if (second >> 11 == 31 || (second >> 11 == 29 && !(second & 1) && isa != Isa::V4T)) {
                const uint32_t to = pc + 4 + high + (uint32_t(second & 0x7FF) << 1);
                i.size = 4;
                i.raw |= uint32_t(second) << 16;
                i.op = second >> 11 == 31 ? Op::Bl : Op::Blx;
                i.target = i.op == Op::Bl ? to | 1 : to & ~3u;
            } else { i.op = Op::BlFirst; with(pc + 4 + high); }
            break;
        }
        case ThumbRow::BL_second: case ThumbRow::BLX_second:
            i.op = ThumbRow(row->op) == ThumbRow::BL_second ? Op::BlSecond : Op::BlxSecond;
            i.rd = i.rn = 14;
            with(uint32_t(h & 0x7FF) << 1);
            break;
        default: if (!decode_media(i, ThumbRow(row->op), h)) return undefined(i, i.why); break;
    }
    const char* const why = refused(i, isa);
    return why ? undefined(i, why) : i;
}

bool Instr::writes_pc() const {
    switch (op) {
        case Op::B: case Op::Bx: case Op::Rfe: return true;
        case Op::Ldm: return list >> 15;
        case Op::Undefined: return true;
        default: return rd == 15 && (data() || loads());
    }
}

}  // namespace nue::legacy::arm::tool::a32
