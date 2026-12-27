// The instruction table: every word belongs to one row at most, both processors have as many words as two independent tables say (research/cpu_sh.md 2.4), fields come out as they went in, and words typed here
// by hand, taken from the maker's manual through other projects' tests, are what the table makes of them.
#include "isa/isa.hpp"
#include "nue_test.h"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::isa;

TEST_CASE(counts) {
    unsigned rows2 = 0, rows4 = 0, words2 = 0, words4 = 0;
    for (unsigned r = 1; r < unsigned(Op::count); ++r) { ++rows4; rows2 += row(Op(r)).level <= 2; }
    CHECK_EQ(rows2, 142u);
    CHECK_EQ(rows4, 209u);
    for (uint32_t w = 0; w < 0x10000; ++w) {
        const Instruction a = decode(0, uint16_t(w), Profile::sh2), b = decode(0, uint16_t(w), Profile::sh4);
        words2 += a.valid();
        words4 += b.valid();
        if (a.valid() && a.op != b.op) { CHECK(a.op == b.op); break; }
    }
    CHECK_EQ(words2, 53752u);
    CHECK_EQ(words4, 59001u);
}

TEST_CASE(no_word_has_two_rows) {
    std::string seen(0x10000, 0);
    unsigned twice = 0;
    for (unsigned r = 1; r < unsigned(Op::count); ++r) {
        const char* p = row(Op(r)).pattern;
        CHECK_EQ(std::strlen(p), size_t(16));
        uint32_t mask = 0, value = 0;
        for (unsigned i = 0; i < 16; ++i) { mask = mask << 1 | (p[i] == '0' || p[i] == '1'); value = value << 1 | (p[i] == '1'); }
        for (uint32_t w = 0; w < 0x10000; ++w) if ((w & mask) == value) { twice += seen[w] != 0; seen[w] = 1; }
    }
    CHECK_EQ(twice, 0u);
}

TEST_CASE(encoding_and_decoding_agree) {
    for (uint32_t w = 0; w < 0x10000; ++w) {
        const Instruction i = decode(0x8C010000, uint16_t(w), Profile::sh4);
        if (i.valid() && encode(i.op, i.n, i.m, i.raw) != w) { CHECK_EQ(encode(i.op, i.n, i.m, i.raw), w); break; }
    }
    CHECK_EQ(encode(Op::mov_reg, 16, 0), 0xFFFF);
    CHECK_EQ(encode(Op::mov_imm, 0, 0, 256), 0xFFFF);
}

struct Known { uint16_t word; Op op; const char* text; };
static const Known kKnown[] = {
    {0xE000, Op::mov_imm, "mov #0,r0"}, {0xE1FE, Op::mov_imm, "mov #-2,r1"}, {0x6146, Op::mov_l_load_inc, "mov.l @r4+,r1"}, {0x4510, Op::dt, "dt r5"}, {0x301C, Op::add, "add r1,r0"}, {0x000B, Op::rts, "rts"},
    {0x0009, Op::nop, "nop"}, {0x4F22, Op::sts_l_pr, "sts.l pr,@-r15"}, {0x4F26, Op::lds_l_pr, "lds.l @r15+,pr"}, {0x410B, Op::jsr, "jsr @r1"}, {0x3412, Op::cmp_hs, "cmp/hs r1,r4"}, {0x4000, Op::shll, "shll r0"},
    {0x001D, Op::mov_w_load_r0, "mov.w @(r0,r1),r0"}, {0x0023, Op::braf, "braf r0"}, {0x8800, Op::cmp_eq_imm, "cmp/eq #0,r0"}, {0x2F06, Op::mov_l_store_dec, "mov.l r0,@-r15"}, {0x400E, Op::ldc_sr, "ldc r0,sr"},
    {0x410E, Op::ldc_sr, "ldc r1,sr"}, {0x402E, Op::ldc_vbr, "ldc r0,vbr"}, {0x002B, Op::rte, "rte"}, {0x001B, Op::sleep, "sleep"}, {0xC320, Op::trapa, "trapa #0x20"}, {0x021F, Op::mac_l, "mac.l @r1+,@r2+"},
    {0x3234, Op::div1, "div1 r3,r2"}, {0x4F03, Op::stc_l_sr, "stc.l sr,@-r15"}, {0xC801, Op::tst_imm, "tst #1,r0"}, {0xC01F, Op::mov_b_store_gbr, "mov.b r0,@(0x1f,gbr)"}, {0x5E31, Op::mov_l_load_disp, "mov.l @(4,r3),r14"},
    {0x1F22, Op::mov_l_store_disp, "mov.l r2,@(8,r15)"}, {0xF3FD, Op::fschg, "fschg"}, {0xFBFD, Op::frchg, "frchg"}, {0xF5FD, Op::ftrv, "ftrv xmtrx,fv4"}, {0xF4FD, Op::fsca, "fsca fpul,dr4"}, {0xF37D, Op::fsrra, "fsrra fr3"},
    {0xF6ED, Op::fipr, "fipr fv8,fv4"}, {0xF45E, Op::fmac, "fmac fr0,fr5,fr4"}, {0x0183, Op::pref, "pref @r1"}, {0x426A, Op::lds_fpscr, "lds r2,fpscr"}, {0xF349, Op::fmov_load_inc, "fmov.s @r4+,fr3"}, {0x4392, Op::invalid, ".word 0x4392"},
    {0x439E, Op::ldc_bank, "ldc r3,r1_bank"}, {0x04B2, Op::stc_bank, "stc r3_bank,r4"}, {0xFFFF, Op::invalid, ".word 0xffff"},
};

TEST_CASE(known_words) {
    for (const Known& k : kKnown) {
        const Instruction i = decode(0x8C010000, k.word, Profile::sh4);
        CHECK(i.op == k.op);
        const std::string text = i.text();
        CHECK_STR(text.c_str(), k.text);
    }
    CHECK(!decode(0, 0xF5FD, Profile::sh2).valid());               // no floating point there
    CHECK(!decode(0, 0x412C, Profile::sh2).valid());               // shad
    CHECK(decode(0, 0x412C, Profile::sh4).op == Op::shad);
}

TEST_CASE(where_things_are) {
    CHECK_EQ(decode(0x8C010008, 0x8FFC, Profile::sh4).target(), 0x8C010004u);                  // bf/s back
    CHECK_EQ(decode(0x1000, 0xA001, Profile::sh2).target(), 0x1006u);
    CHECK_EQ(decode(0x1000, 0xBFFE, Profile::sh2).target(), 0x1000u);                          // bsr to itself
    CHECK_EQ(decode(0x1000, 0xD104, Profile::sh2).target(), 0x1014u);
    CHECK_EQ(decode(0x1002, 0xD104, Profile::sh2).target(), 0x1014u);                          // from (pc + 4) & ~3
    CHECK_EQ(decode(0x1002, 0x9104, Profile::sh2).target(), 0x100Eu);
    CHECK_EQ(decode(0x1002, 0xC701, Profile::sh2).target(), 0x1008u);
    CHECK_EQ(decode(0, 0x1F22, Profile::sh2).displacement(), 8u);
    CHECK_EQ(decode(0, 0x8511, Profile::sh2).displacement(), 2u);
    CHECK_EQ(decode(0, 0xE180, Profile::sh2).simm(), -128);
    const Instruction jsr = decode(0, 0x410B, Profile::sh2);
    CHECK(jsr.is(kBranch) && jsr.is(kCall) && jsr.is(kIndirect) && jsr.is(kDelayed) && jsr.is(kNotInSlot) && !jsr.is(kConditional));
    CHECK_EQ(int(jsr.m), 1);
}

TEST_MAIN_BEGIN
RUN(counts);
RUN(no_word_has_two_rows);
RUN(encoding_and_decoding_agree);
RUN(known_words);
RUN(where_things_are);
TEST_MAIN_END
