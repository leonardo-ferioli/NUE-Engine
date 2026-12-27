// What the ARMv5TE added for signal processing: additions that saturate, and multiplications of halves of registers. x picks the half of rm and y that of rs.
#include "a32/decode/tables.hpp"

namespace nue::legacy::arm::tool::a32 {

bool decode_dsp(Instr& i, ArmRow row, uint32_t w) {
    const auto at = [w](uint32_t bit) { return int8_t(w >> bit & 15); };
    switch (row) {
        case ArmRow::QADD: case ArmRow::QSUB: case ArmRow::QDADD: case ArmRow::QDSUB:       // rm and rn, of which the last two double rn first
            i.op = Op(uint32_t(Op::Qadd) + (w >> 21 & 3));
            i.rd = at(12);
            i.rn = at(16);
            i.rm = at(0);
            return true;
        case ArmRow::SMLAxy: i.op = Op::Smla; i.rn = at(12); break;
        case ArmRow::SMULxy: i.op = Op::Smul; break;
        case ArmRow::SMLAWy: i.op = Op::Smlaw; i.rn = at(12); break;                        // 32 by 16 bits, of which the upper 32 of 48 count: rm has no half
        case ArmRow::SMULWy: i.op = Op::Smulw; break;
        case ArmRow::SMLALxy: i.op = Op::Smlalxy; break;
        default: return false;
    }
    i.rm = at(0);
    i.rs = at(8);
    i.rd = at(16);
    if (i.op == Op::Smlalxy) { i.rd = at(12); i.rd2 = at(16); }
    i.x = i.op != Op::Smlaw && i.op != Op::Smulw && (w >> 5 & 1);
    i.y = w >> 6 & 1;
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
