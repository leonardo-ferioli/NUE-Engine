// The ARMv6 through the decoder: words for every row of the table that it added, with the texts that LLVM's disassembler gives them (a32/media/make_words.py), the words around
// them that are none, all halfwords of Thumb, and the records themselves where a text does not show them.
#include "a32/decode/compare.hpp"
#include "a32/decode/tables.hpp"
#include "nue_test.h"

#include <set>

using namespace decode_test;
using a32::Instr;
using a32::Op;

namespace {

struct Word { uint32_t word; const char* text; };
constexpr Word kWords[] = {
#include "a32/media/words.inc"
};
constexpr uint32_t kNone[] = {
#include "a32/media/none.inc"
};
struct Case { bool thumb; uint32_t word; const char* text; };
constexpr Case kCases[] = {
#include "a32/media/cases.inc"
};
constexpr uint32_t kPlace = 0x00100000;

bool added(Op op) { return op >= Op::Sxtb && op <= Op::Sev; }                                          // by the ARMv6, except for floating point
Instr arm(uint32_t word) { return a32::decode_arm(kPlace, word, Isa::V6K); }
Instr thumb(uint32_t half) { return a32::decode_thumb(kPlace, uint16_t(half), 0, Isa::V6K); }

}  // namespace

TEST_CASE(words_and_their_texts) {
    for (const Word& w : kWords) {
        const Instr i = arm(w.word);
        const std::string text = a32::format(i);
        if (text != w.text) std::printf("  %08X\n", w.word);
        CHECK(same(text, w.text));
        CHECK(added(i.op) && i.pc == kPlace && i.raw == w.word && i.size == 4 && !i.thumb && !i.why);
        for (const Isa older : {Isa::V4T, Isa::V5TE}) {                                                // the hints are a move into no field of the status register there
            const Op op = a32::decode_arm(kPlace, w.word, older).op;
            CHECK(op == Op::Undefined || (op == Op::Nop && (w.word & 0x0FFFFFF0) == 0x0320F000));
        }
    }
    for (const Case& k : kCases) {
        const Instr i = k.thumb ? thumb(k.word) : arm(k.word);
        CHECK(same(a32::format(i), k.text));
        CHECK(added(i.op) && i.thumb == k.thumb && i.size == (k.thumb ? 2 : 4));
    }
}
TEST_CASE(words_that_are_none) {
    for (const uint32_t w : kNone) {
        const Instr i = arm(w);
        if (added(i.op)) std::printf("  %08X %s\n", w, a32::format(i).c_str());
        CHECK(!added(i.op));
    }
}
TEST_CASE(every_row) {                                                                                 // and every operation: nothing that the ARMv6 added is out of reach
    std::set<uint16_t> rows;
    std::set<Op> ops;
    for (const Word& w : kWords) {
        const Row* const row = a32::arm_table().find(w.word, Since::V6);
        CHECK(row && row->since == Since::V6);
        if (row) rows.insert(row->op);
        ops.insert(arm(w.word).op);
    }
    for (const Row& row : a32::arm_table().rows()) {
        const a32::ArmRow op = a32::ArmRow(row.op);
        if (row.since != Since::V6 || op == a32::ArmRow::BXJ || op == a32::ArmRow::NOP) continue;     // arm.cpp has these two
        if (!rows.count(row.op)) std::printf("  no word for %s\n", row.name);
        CHECK(rows.count(row.op));
    }
    for (int op = int(Op::Sxtb); op <= int(Op::Sev); ++op) {
        if (!ops.count(Op(op))) std::printf("  no word for %s\n", a32::op_name(Op(op)));
        CHECK(ops.count(Op(op)));
    }
}
// Thumb has seven of them, and the two that change the processor's state. Everything else is what it was on the ARMv5TE.
TEST_CASE(all_of_thumb) {
    uint32_t wrong = 0, news = 0;
    for (uint32_t h = 0; h < 0x10000; ++h) {
        const std::string before = thumb_text(kPlace, h, 0, Isa::V5TE), now = thumb_text(kPlace, h, 0, Isa::V6K);
        std::string wanted = before;
        const auto two = [&](const char* name) { wanted = fmt::format("{} r{}, r{}", name, h & 7, h >> 3 & 7); };
        const uint32_t high = h >> 6;
        if (high == 0x2C8) two("sxth");
        else if (high == 0x2C9) two("sxtb");
        else if (high == 0x2CA) two("uxth");
        else if (high == 0x2CB) two("uxtb");
        else if (high == 0x2E8) two("rev");
        else if (high == 0x2E9) two("rev16");
        else if (high == 0x2EB) two("revsh");
        else if (h == 0xB650) wanted = "setend le";
        else if ((h & 0xFFE8) == 0xB660 && (h & 7)) {
            wanted = h & 0x10 ? "cpsid " : "cpsie ";
            for (const uint32_t bit : {4u, 2u, 1u}) if (h & bit) wanted += bit == 4 ? "a" : bit == 2 ? "i" : "f";
        }
        news += wanted != before;
        if (now == wanted) continue;
        if (++wrong <= 8) std::printf("  %04X \"%s\", and not \"%s\"\n", h, now.c_str(), wanted.c_str());
    }
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(news, 7u * 64 + 1 + 14);
}
// What a refused word says for itself, in the message of the analysis.
TEST_CASE(reasons) {
    const auto says = [](const Instr& i, const char* what) {
        const bool good = i.op == Op::Undefined && i.why && std::string(i.why).find(what) != std::string::npos && i.rd == -1 && i.rn == -1 && i.imm == 0;
        if (!good) std::printf("  %08X: %s\n", i.raw, a32::format(i).c_str());
        return good;
    };
    CHECK(says(arm(0xF1010200), "setend be"));
    CHECK(says(thumb(0xB658), "setend be"));
    CHECK(says(arm(0xE611FF12), "pc in"));                       // sadd16 pc, r1, r2
    CHECK(says(arm(0xE7411312), "both halves"));                 // smlald r1, r1, r2, r3
    CHECK(says(arm(0xE1811F92), "address or its value"));        // strex r1, r2, [r1]
    CHECK(says(arm(0xE1A13F92), "address or its value"));        // strexd r3, r2, r3, [r1]
    CHECK(says(arm(0xE1B11F9F), "odd register"));                // ldrexd r1, r2, [r1]
    CHECK(says(arm(0xE1B1EF9F), "lr and pc"));                   // ldrexd lr, pc, [r1]
    CHECK(says(arm(0xE1910F9F | 15 << 12), "exclusive"));        // ldrex pc, [r1]
    CHECK(says(arm(0xF1020016), "mode"));                        // cps #0x16: the monitor's, which came with TrustZone
    CHECK(says(arm(0xF1080000), "what it changes"));             // cpsie, and nothing
    CHECK(says(thumb(0xB660), "what it changes"));
    CHECK(says(arm(0xF8BF0A00), "through pc"));                  // rfeia pc!
    CHECK(arm(0xE6BF0F32 & ~0x100u).why == nullptr);             // rev with a bit that has to be one: no row has it
}
// Registers and numbers in the places that instr.hpp gives them.
TEST_CASE(records) {
    Instr i = arm(0xE7543211);                                   // smmla r4, r1, r2, r3: the sum is `rn`
    CHECK(i.rd == 4 && i.rm == 1 && i.rs == 2 && i.rn == 3 && i.rd2 == -1 && !i.x && !i.round);
    i = arm(0xE75432F1);                                         // smmlsr r4, r1, r2, r3
    CHECK(i.op == Op::Smmls && i.round && !i.x);
    i = arm(0xE7443271);                                         // smlsldx r3, r4, r1, r2: low, high
    CHECK(i.op == Op::Smlsld && i.rd == 3 && i.rd2 == 4 && i.rn == -1 && i.x && !i.round);
    i = arm(0xE704F251);                                         // smusd: nothing is added
    CHECK(i.op == Op::Smlsd && i.rn == -1 && !i.x);
    i = arm(0xE6A70051);                                         // ssat r0, #8, r1, asr #32
    CHECK(i.bits == 8 && i.shift == a32::Shift::Asr && i.amount == 32 && i.rn == -1 && i.rs == -1);
    i = arm(0xE6710F52);                                         // uhsax
    CHECK(i.op == Op::ParallelSax && i.parallel == a32::Parallel::Uh);
    i = arm(0xE1B14F9F);                                         // ldrexd r4, r5, [r1]
    CHECK(i.rd == 4 && i.rd2 == 5 && i.rn == 1 && i.rm == -1);
    i = arm(0xF96D0513);                                         // srsdb sp!, #0x13
    CHECK(i.rn == 13 && i.rd == -1 && i.pre && !i.add && i.writeback && i.imm == 0x13 && !i.writes_pc());
    i = arm(0xF8B10A00);                                         // rfeia r1!
    CHECK(i.rn == 1 && !i.pre && i.add && i.writeback && i.writes_pc() && i.cond == a32::kAlways);
    i = arm(0xF10E0093);                                         // cpsid i, #0x13
    CHECK(i.op1 == 3 && i.fields == 2 && i.has_imm && i.imm == 0x13);
    i = thumb(0xB662);                                           // cpsie i
    CHECK(i.op1 == 2 && i.fields == 2 && !i.has_imm);
    i = arm(0x16510F92);                                         // uadd8ne
    CHECK(i.cond == 1 && !i.s);
}

TEST_MAIN_BEGIN
RUN(words_and_their_texts);
RUN(words_that_are_none);
RUN(every_row);
RUN(all_of_thumb);
RUN(reasons);
RUN(records);
TEST_MAIN_END
