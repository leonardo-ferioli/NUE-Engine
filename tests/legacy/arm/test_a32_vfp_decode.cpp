// VFPv2 through the decoder: words for every row of the table with the texts that LLVM's disassembler gives them (a32/vfp/make_words.py), the words around them that are nothing on
// the ARM11, the reasons of what is refused, and the records where a text does not show them.
#include "a32/decode/compare.hpp"
#include "a32/decode/tables.hpp"
#include "nue_test.h"

#include <set>
#include <string_view>

using namespace decode_test;
using a32::Instr;
using a32::Op;
using a32::VfpRow;

namespace {

struct Word { uint32_t word; const char* text; };
constexpr Word kWords[] = {
#include "a32/vfp/words.inc"
};
constexpr uint32_t kNone[] = {
#include "a32/vfp/none.inc"
};
constexpr uint32_t kPlace = 0x00100000;

bool is_vfp(Op op) { return op >= Op::Vmla && op <= Op::Vstm; }
Instr arm(uint32_t word) { return a32::decode_arm(kPlace, word, Isa::V6K); }

// The upper half of a double register, to and from the processor (fmdhr, fmrdh). The VFP of the ARM11 has both; the table gives their rows to the ARMv7, which has more in the same
// place, so decode_arm() may not know them. decode_vfp() does.
bool upper_half(uint32_t w) { return (w & 0x0FE00F7F) == 0x0E200B10; }
Instr upper(uint32_t w) {
    Instr i;
    i.pc = kPlace;
    i.raw = w;
    i.cond = uint8_t(w >> 28);
    const Row* const row = a32::vfp_table().find(w, Since::V7);
    return row && decode_vfp(i, VfpRow(row->op), w) ? i : undefined(i, i.why);
}

}  // namespace

TEST_CASE(words_and_their_texts) {
    uint32_t open = 0;
    for (const Word& w : kWords) {
        Instr i = arm(w.word);
        if (upper_half(w.word)) {
            open += i.op == Op::Undefined;
            if (i.op != Op::Undefined) CHECK(same(a32::format(i), w.text));
            i = upper(w.word);
        }
        const std::string text = a32::format(i);
        if (text != w.text) std::printf("  %08X\n", w.word);
        CHECK(same(text, w.text));
        CHECK(is_vfp(i.op) && i.pc == kPlace && i.raw == w.word && i.size == 4 && !i.thumb && !i.why && !i.writes_pc());
        for (const Isa older : {Isa::V4T, Isa::V5TE}) CHECK(a32::decode_arm(kPlace, w.word, older).op == Op::Undefined);
    }
    if (open) std::printf("  %u words of the upper half of a double register: the table of rows gives them to a later processor\n", open);
}
TEST_CASE(words_that_are_none) {
    for (const uint32_t w : kNone) {
        const Instr i = arm(w);
        if (i.op != Op::Undefined) std::printf("  %08X %s\n", w, a32::format(i).c_str());
        CHECK(i.op == Op::Undefined);
        if (upper_half(w)) CHECK(upper(w).op == Op::Undefined);
    }
}
TEST_CASE(every_row) {                                          // and every operation
    std::set<uint16_t> rows;
    std::set<Op> ops;
    for (const Word& w : kWords) {
        if (const Row* const row = a32::vfp_table().find(w.word, Since::V6)) rows.insert(row->op);
        ops.insert(arm(w.word).op);
    }
    for (const Row& row : a32::vfp_table().rows()) {
        if (row.since != Since::V6 || VfpRow(row.op) == VfpRow::UDF) continue;
        if (!rows.count(row.op)) std::printf("  no word for %s\n", row.name);
        CHECK(rows.count(row.op));
    }
    for (int op = int(Op::Vmla); op <= int(Op::Vstm); ++op) {
        if (!ops.count(Op(op))) std::printf("  no word for %s\n", a32::op_name(Op(op)));
        CHECK(ops.count(Op(op)));
    }
}
TEST_CASE(reasons) {
    const auto says = [](uint32_t word, const char* what) {
        const Instr i = arm(word);
        const bool good = i.op == Op::Undefined && i.why && std::string_view(i.why).find(what) != std::string_view::npos && i.vd == -1 && i.vm == -1 && i.rn == -1 && i.imm == 0 && !i.wide;
        if (!good) std::printf("  %08X: %s\n", word, a32::format(i).c_str());
        return good;
    };
    CHECK(says(0xEE710B02, "above d15"));                       // vadd.f64 d16, d1, d2
    CHECK(says(0xEE310B82, "above d15"));                       // vadd.f64 d0, d17, d2
    CHECK(says(0xEE310B22, "above d15"));                       // vadd.f64 d0, d1, d18
    CHECK(says(0xED900B02 | 1 << 22, "above d15"));             // vldr d16, [r0, #8]
    CHECK(says(0xEE10FA10, "pc in a transfer"));                // vmov pc, s0
    CHECK(says(0xEC5F0B12, "pc in a transfer"));                // vmov r0, pc, d2
    CHECK(says(0xEEE1FA10, "pc in a transfer"));                // vmsr fpscr, pc
    CHECK(says(0xEC500B12, "into one register"));               // vmov r0, r0, d2
    CHECK(says(0xEC410A3F, "s31"));                             // vmov s31, s32, r0, r1
    CHECK(says(0xEC900A00, "no registers"));                    // vldmia r0, {}
    CHECK(says(0xEC900B01, "no registers"));                    // fldmiax r0, {}
    CHECK(says(0xECD0FA02, "after the last"));                  // vldmia r0, {s31, s32}
    CHECK(says(0xEC90FB04, "after the last"));                  // vldmia r0, {d15, d16}
    CHECK(says(0xECBF0A02, "moves pc"));                        // vldmia pc!, {s0, s1}
    CHECK(says(0xEDB00A02, "neither up nor down"));             // P, U and W together
    CHECK(says(0xEC300A02, "neither up nor down"));             // only W
    for (const uint32_t later : {0xEEB70A00u, 0xEEA00A81u, 0xEEB20A60u, 0xEEBA0AC0u, 0xEE800B10u})                                                 // vmov #1, vfma, vcvtb, vcvt with a fraction, vdup
        CHECK(arm(later).op == Op::Undefined && !arm(later).why);
}
TEST_CASE(records) {
    Instr i = arm(0xEE784A8D);                                  // vadd.f32 s9, s17, s26
    CHECK(i.op == Op::Vadd && i.vd == 9 && i.vn == 17 && i.vm == 26 && !i.wide && i.rd == -1 && i.rn == -1 && i.rm == -1 && !i.s);
    i = arm(0xEEB5ABC0);                                        // vcmpe.f64 d10, #0
    CHECK(i.op == Op::Vcmpe && i.vd == 10 && i.vm == -1 && i.wide);
    i = arm(0xEEF7ABCC);                                        // vcvt.f32.f64 s21, d12
    CHECK(i.op == Op::VcvtFloat && i.wide && i.vd == 21 && i.vm == 12);
    i = arm(0xEEB7CAE4);                                        // vcvt.f64.f32 d12, s9
    CHECK(i.op == Op::VcvtFloat && !i.wide && i.vd == 12 && i.vm == 9);
    i = arm(0xEEB89BCB);                                        // vcvt.f64.s32 d9, s22
    CHECK(i.op == Op::VcvtFromInt && i.x && i.wide && i.vd == 9 && i.vm == 22);
    i = arm(0xEEFC9B4B);                                        // vcvtr.u32.f64 s19, d11
    CHECK(i.op == Op::VcvtToInt && !i.x && i.round && i.wide && i.vd == 19 && i.vm == 11);
    i = upper(0xEE292B10);                                      // vmov.32 d9[1], r2
    CHECK(i.op == Op::VmovFromCore && i.wide && i.x && i.vn == 9 && i.rd == 2);
    i = arm(0xEE092B10);                                        // vmov.32 d9[0], r2
    CHECK(i.op == Op::VmovFromCore && i.wide && !i.x && i.vn == 9 && i.rd == 2);
    i = arm(0xEC432A3E);                                        // vmov s29, s30, r2, r3
    CHECK(i.op == Op::VmovPairFromCore && i.vm == 29 && i.rd == 2 && i.rd2 == 3 && !i.wide && i.rn == -1);
    i = arm(0xEEF1FA10);                                        // vmrs apsr_nzcv, fpscr: the flags, and no jump
    CHECK(i.op == Op::Vmrs && i.s && i.rd == 15 && !i.writes_pc());
    CHECK(!arm(0xEEF13A10).s);                                  // vmrs r3, fpscr
    i = arm(0xED9F2B02);                                        // vldr d2, [pc, #8]
    CHECK(i.op == Op::Vldr && i.target == kPlace + 16 && i.has_imm && i.imm == 8 && i.add && i.pre && !i.writeback && i.rn == 15 && i.rd == -1);
    CHECK(arm(0xED8F2B02).target == a32::kUnknown);             // vstr: no literal
    i = arm(0xED2D8B04);                                        // vpush {d8, d9}
    CHECK(i.op == Op::Vstm && i.vd == 8 && i.count == 2 && i.imm == 16 && i.rn == 13 && i.pre && !i.add && i.writeback && i.wide);
    i = arm(0xECB00B05);                                        // fldmiax r0!, {d0, d1}: the base moves by a word more
    CHECK(i.op == Op::Vldm && i.count == 2 && i.imm == 20 && i.wide && !i.pre && i.add);
    i = arm(0xEC900A20);                                        // vldmia r0, {s0-s31}
    CHECK(i.op == Op::Vldm && i.count == 32 && i.imm == 128 && !i.writeback);
    i = arm(0x0E300A81);
    CHECK(i.cond == 0 && i.op == Op::Vadd);
}

TEST_MAIN_BEGIN
RUN(words_and_their_texts);
RUN(words_that_are_none);
RUN(every_row);
RUN(reasons);
RUN(records);
TEST_MAIN_END
