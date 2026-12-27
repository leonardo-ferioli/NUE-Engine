// What the ARMv6 added: instructions on parts of a register, dual multiplications, exclusive loads and stores, processor state and hints. ARM state first, then the few that
// Thumb has. The words that the architecture leaves open are refused here, with the reason, because rules.cpp does not look at these records.
#include "a32/decode/tables.hpp"

namespace nue::legacy::arm::tool::a32 {
namespace {

// Each group below says whether the row is one of its own. A word of its own that it refuses has a reason in `why`.
void refuse(Instr& i, bool wrong, const char* why) { if (wrong && !i.why) i.why = why; }
void without_pc(Instr& i) { refuse(i, i.rd == 15 || i.rn == 15 || i.rm == 15 || i.rs == 15 || i.rd2 == 15, "pc in an instruction on parts of registers"); }
bool is_mode(uint32_t v) { return v == 0x10 || v == 0x11 || v == 0x12 || v == 0x13 || v == 0x17 || v == 0x1B || v == 0x1F; }
const char* const kNoChange = "cps that does not say what it changes";
const char* const kNoMode = "a mode that the processor does not have";
const char* const kBigEndian = "setend be: data in big-endian order, which no title is known to use";

// Rn in bits 19 to 16, Rd in 15 to 12, Rm in 3 to 0: everything but the multiplications.
void three(Instr& i, Op op, uint32_t w) {
    i.op = op;
    i.rn = int8_t(w >> 16 & 15);
    i.rd = int8_t(w >> 12 & 15);
    i.rm = int8_t(w & 15);
}
void two(Instr& i, Op op, uint32_t w) { three(i, op, w); i.rn = -1; }
// Rd in bits 19 to 16, what is added in 15 to 12 (15: nothing), Rs in 11 to 8, Rm in 3 to 0.
void product(Instr& i, Op op, uint32_t w) {
    i.op = op;
    i.rd = int8_t(w >> 16 & 15);
    i.rn = int8_t(w >> 12 & 15);
    i.rs = int8_t(w >> 8 & 15);
    i.rm = int8_t(w & 15);
}
void long_product(Instr& i, Op op, uint32_t w) {                // the high half is where a product has its result, the low half where it has what is added
    product(i, op, w);
    i.rd2 = i.rd;
    i.rd = i.rn;
    i.rn = -1;
}
void shifted(Instr& i, uint32_t w) {                            // lsl #0 to #31, or asr #1 to #32 with 32 written as 0
    const uint32_t n = w >> 7 & 31;
    if (w >> 6 & 1) { i.shift = Shift::Asr; i.amount = uint8_t(n ? n : 32); }
    else if (n) { i.shift = Shift::Lsl; i.amount = uint8_t(n); }
}

bool fill_parts(Instr& i, ArmRow row, uint32_t w) {
    const auto extend = [&](Op op) { three(i, op, w); i.rotate = uint8_t((w >> 10 & 3) * 8); };
    const auto saturate = [&](Op op, uint32_t bits) { two(i, op, w); i.bits = uint8_t(bits); };
    switch (row) {
        case ArmRow::SXTAB: extend(Op::Sxtb); return true;
        case ArmRow::SXTAB16: extend(Op::Sxtb16); return true;
        case ArmRow::SXTAH: extend(Op::Sxth); return true;
        case ArmRow::UXTAB: extend(Op::Uxtb); return true;
        case ArmRow::UXTAB16: extend(Op::Uxtb16); return true;
        case ArmRow::UXTAH: extend(Op::Uxth); return true;
        // pc in the place of what is added: nothing is
        case ArmRow::SXTB: extend(Op::Sxtb); i.rn = -1; return true;
        case ArmRow::SXTB16: extend(Op::Sxtb16); i.rn = -1; return true;
        case ArmRow::SXTH: extend(Op::Sxth); i.rn = -1; return true;
        case ArmRow::UXTB: extend(Op::Uxtb); i.rn = -1; return true;
        case ArmRow::UXTB16: extend(Op::Uxtb16); i.rn = -1; return true;
        case ArmRow::UXTH: extend(Op::Uxth); i.rn = -1; return true;

        case ArmRow::REV: two(i, Op::Rev, w); return true;
        case ArmRow::REV16: two(i, Op::Rev16, w); return true;
        case ArmRow::REVSH: two(i, Op::Revsh, w); return true;
        case ArmRow::PKHBT: three(i, Op::Pkhbt, w); shifted(i, w); return true;
        case ArmRow::PKHTB: three(i, Op::Pkhtb, w); shifted(i, w); return true;
        case ArmRow::SEL: three(i, Op::Sel, w); return true;

        // A signed width is written one less than it is.
        case ArmRow::SSAT: saturate(Op::Ssat, (w >> 16 & 31) + 1); shifted(i, w); return true;
        case ArmRow::USAT: saturate(Op::Usat, w >> 16 & 31); shifted(i, w); return true;
        case ArmRow::SSAT16: saturate(Op::Ssat16, (w >> 16 & 15) + 1); return true;
        case ArmRow::USAT16: saturate(Op::Usat16, w >> 16 & 15); return true;

#define EACH_KIND(what) case ArmRow::S##what: case ArmRow::Q##what: case ArmRow::SH##what: case ArmRow::U##what: case ArmRow::UQ##what: case ArmRow::UH##what:
        EACH_KIND(ADD16) EACH_KIND(ASX) EACH_KIND(SAX) EACH_KIND(SUB16) EACH_KIND(ADD8) EACH_KIND(SUB8) {
#undef EACH_KIND
            const uint32_t what = w >> 5 & 7;                   // 0 to 4 in the order of Op, and 7
            three(i, what == 7 ? Op::ParallelSub8 : Op(uint32_t(Op::ParallelAdd16) + what), w);
            i.parallel = Parallel((w >> 22 & 1) * 3 + (w >> 20 & 3) - 1);
            return true;
        }
        default: return false;
    }
}
bool parts(Instr& i, ArmRow row, uint32_t w) {
    if (!fill_parts(i, row, w)) return false;
    without_pc(i);
    return true;
}

bool products(Instr& i, ArmRow row, uint32_t w) {
    i.x = w >> 5 & 1;                                           // of the dual ones: the halves of Rs change places. Bit 5 rounds the others, and is 0 in the rest
    switch (row) {
        case ArmRow::USADA8: product(i, Op::Usad8, w); break;
        case ArmRow::USAD8: product(i, Op::Usad8, w); i.rn = -1; break;
        case ArmRow::SMLAD: product(i, Op::Smlad, w); break;
        case ArmRow::SMUAD: product(i, Op::Smlad, w); i.rn = -1; break;
        case ArmRow::SMLSD: product(i, Op::Smlsd, w); break;
        case ArmRow::SMUSD: product(i, Op::Smlsd, w); i.rn = -1; break;
        case ArmRow::SMMLA: product(i, Op::Smmla, w); break;
        case ArmRow::SMMUL: product(i, Op::Smmla, w); i.rn = -1; break;
        case ArmRow::SMMLS: product(i, Op::Smmls, w); break;
        case ArmRow::SMLALD: long_product(i, Op::Smlald, w); break;
        case ArmRow::SMLSLD: long_product(i, Op::Smlsld, w); break;
        case ArmRow::UMAAL: long_product(i, Op::Umaal, w); break;
        default: i.x = false; return false;
    }
    if (i.op == Op::Smmla || i.op == Op::Smmls) { i.round = i.x; i.x = false; }
    without_pc(i);
    refuse(i, i.rd == i.rd2, "a product with both halves in one register");
    return true;
}

bool exclusive(Instr& i, ArmRow row, uint32_t w) {
    const auto load = [&](Op op) { three(i, op, w); i.rm = -1; };
    switch (row) {
        case ArmRow::LDREX: load(Op::Ldrex); break;
        case ArmRow::LDREXB: load(Op::Ldrexb); break;
        case ArmRow::LDREXH: load(Op::Ldrexh); break;
        case ArmRow::LDREXD: load(Op::Ldrexd); break;
        case ArmRow::STREX: three(i, Op::Strex, w); break;
        case ArmRow::STREXB: three(i, Op::Strexb, w); break;
        case ArmRow::STREXH: three(i, Op::Strexh, w); break;
        case ArmRow::STREXD: three(i, Op::Strexd, w); break;
        case ArmRow::CLREX: i.op = Op::Clrex; return true;
        default: return false;
    }
    refuse(i, i.rd == 15 || i.rn == 15 || i.rm == 15, "pc in an exclusive access");
    const int first = i.op == Op::Ldrexd ? i.rd : i.op == Op::Strexd ? i.rm : 0;
    refuse(i, first & 1, "a pair that begins with an odd register");
    refuse(i, first == 14, "a pair of lr and pc");
    if (i.op == Op::Ldrexd) i.rd2 = int8_t(i.rd + 1);
    refuse(i, i.rm >= 0 && (i.rd == i.rn || i.rd == i.rm || (i.op == Op::Strexd && i.rd == i.rm + 1)), "an exclusive store that answers in its address or its value");
    return true;
}

bool processor(Instr& i, ArmRow row, uint32_t w) {
    switch (row) {
        case ArmRow::CPS: {
            const bool to_mode = w >> 17 & 1;
            const uint32_t mode = w & 31;
            i.op = Op::Cps;
            i.op1 = uint8_t(w >> 18 & 3);
            i.fields = uint8_t(w >> 6 & 7);
            refuse(i, i.op1 == 1 || (i.op1 == 0 && !to_mode) || (i.op1 != 0) != (i.fields != 0), kNoChange);
            refuse(i, to_mode ? !is_mode(mode) : mode != 0, kNoMode);
            i.has_imm = to_mode;
            i.imm = mode;
            return true;
        }
        case ArmRow::SETEND:
            refuse(i, w >> 9 & 1, kBigEndian);
            i.op = Op::Setend;
            return true;
        case ArmRow::SRS: case ArmRow::RFE:
            i.op = row == ArmRow::SRS ? Op::Srs : Op::Rfe;
            i.pre = w >> 24 & 1;
            i.add = w >> 23 & 1;
            i.writeback = w >> 21 & 1;
            i.rn = int8_t(w >> 16 & 15);
            if (i.op == Op::Rfe) { refuse(i, i.rn == 15, "a return from an exception through pc"); return true; }
            i.imm = w & 31;
            refuse(i, !is_mode(i.imm), kNoMode);
            return true;
        case ArmRow::YIELD: i.op = Op::Yield; return true;
        case ArmRow::WFE: i.op = Op::Wfe; return true;
        case ArmRow::WFI: i.op = Op::Wfi; return true;
        case ArmRow::SEV: i.op = Op::Sev; return true;
        default: return false;
    }
}

}  // namespace

bool decode_media(Instr& i, ArmRow row, uint32_t w) {
    return (parts(i, row, w) || products(i, row, w) || exclusive(i, row, w) || processor(i, row, w)) && !i.why;
}

bool decode_media(Instr& i, ThumbRow row, uint32_t h) {
    Op op = Op::Undefined;
    switch (row) {
        case ThumbRow::SXTB: op = Op::Sxtb; break;
        case ThumbRow::SXTH: op = Op::Sxth; break;
        case ThumbRow::UXTB: op = Op::Uxtb; break;
        case ThumbRow::UXTH: op = Op::Uxth; break;
        case ThumbRow::REV: op = Op::Rev; break;
        case ThumbRow::REV16: op = Op::Rev16; break;
        case ThumbRow::REVSH: op = Op::Revsh; break;
        case ThumbRow::CPS:
            i.op = Op::Cps;
            i.op1 = uint8_t(2 | (h >> 4 & 1));
            i.fields = uint8_t(h & 7);
            refuse(i, !i.fields, kNoChange);
            return !i.why;
        case ThumbRow::SETEND:
            i.op = Op::Setend;
            refuse(i, h >> 3 & 1, kBigEndian);
            return !i.why;
        default: return false;
    }
    i.op = op;
    i.rd = int8_t(h & 7);
    i.rm = int8_t(h >> 3 & 7);
    return true;
}

}  // namespace nue::legacy::arm::tool::a32
