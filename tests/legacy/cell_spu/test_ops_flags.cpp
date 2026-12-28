// The flags that single precision leaves in FPSCR, one by one: rows with what section 9.1 of the document makes of them, computed outside in exact fractions, each in all four
// words. The comparison with the reference over many operands is in test_ops.cpp; here is also whether such operands would notice a flag that is missing.
#include "nue_test.h"
#include "reference_cases.hpp"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;
using isa::Op;

namespace {
constexpr uint32_t kD = kSpuSingleDiffers, kU = kSpuSingleUnderflow | kSpuSingleDiffers, kO = kSpuSingleOverflow | kSpuSingleDiffers;
struct Row { Op op; uint32_t a, b, c; int32_t i8; uint32_t result, flags; };
const Row kRows[] = {
    {Op::fa, 0x3F800000, 0x3F800000, 0, 0, 0x40000000, 0},              // 1 + 1
    {Op::fa, 0x3F800000, 0xBF800000, 0, 0, 0, 0},                       // 1 - 1: a result that is 0 is no underflow
    {Op::fa, 0, 0x80000000, 0, 0, 0, 0},                                // zeros of either sign are ordinary
    {Op::fa, 0x7F000000, 0x7F000000, 0, 0, 0x7F800000, kD},             // 2^128 is a number here, and infinity to IEEE
    {Op::fa, 0x7F7FFFFF, 0x7F7FFFFF, 0, 0, 0x7FFFFFFF, kD},             // the largest number, reached exactly
    {Op::fa, 0x7F800000, 0x7F800000, 0, 0, 0x7FFFFFFF, kO},             // 2^129
    {Op::fa, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, 0xFFFFFFFF, kO},
    {Op::fa, 0x7FFFFFFF, 0x3F800000, 0, 0, 0x7FFFFFFF, kO},             // the largest and 1: larger, before it is cut
    {Op::fa, 0x7FFFFFFF, 0xBF800000, 0, 0, 0x7FFFFFFE, kD},
    {Op::fa, 0x7F800000, 0xFF800000, 0, 0, 0, kD},                      // 0, but of operands with the largest exponent
    {Op::fa, 0x3F800000, 0x00000001, 0, 0, 0x3F800000, kD},             // a denormal operand
    {Op::fs, 0x00800001, 0x00800000, 0, 0, 0, kU},                      // 2^-149
    {Op::fs, 0x00800000, 0x00800000, 0, 0, 0, 0},
    {Op::fs, 0x01000000, 0x00800000, 0, 0, 0x00800000, 0},              // 2^-126, the smallest
    {Op::fm, 0x20000000, 0x20000000, 0, 0, 0x00800000, 0},              // the same as a product
    {Op::fm, 0x20000000, 0x1F800000, 0, 0, 0, kU},                      // 2^-127
    {Op::fm, 0x5F800000, 0x5F800000, 0, 0, 0x7F800000, kD},             // 2^128
    {Op::fm, 0x5F800000, 0x60000000, 0, 0, 0x7FFFFFFF, kO},             // 2^129
    {Op::fm, 0, 0x7FFFFFFF, 0, 0, 0, kD},                               // 0 times "a NaN"
    {Op::fma, 0x71800000, 0x4D800000, 0xFF000000, 0, 0x7F000000, 0},    // 2^128 - 2^127: the product by itself does not count
    {Op::fma, 0x71800000, 0x4E000000, 0, 0, 0x7FFFFFFF, kO},
    {Op::fma, 0x0D800000, 0x26800000, 0x00800000, 0, 0x00800000, 0},    // a product far below the smallest number, added to it
    {Op::fma, 0x0D800000, 0xA6800000, 0x00800000, 0, 0, kU},            // and taken off
    {Op::fms, 0x71800000, 0x4D800000, 0x7F000000, 0, 0x7F000000, 0},
    {Op::fms, 0x3F800000, 0x3F800000, 0x00000001, 0, 0x3F800000, kD},   // only the third operand is denormal
    {Op::fnms, 0x3F800000, 0x3F800000, 0x3F800000, 0, 0, 0},
    {Op::fnms, 0x3F800000, 0x00800001, 0x00800000, 0, 0, kU},
    {Op::fnms, 0x5F800000, 0x60000000, 0, 0, 0xFFFFFFFF, kO},
    {Op::fi, 0x3F800000, 0x3F800000, 0, 0, 0x3F800000, 0},
    {Op::fi, 0x3F800000, 0x008003FF, 0, 0, 0x00800000, 0},              // the smallest number, no step taken off
    {Op::fi, 0x3F87FFFF, 0x008003FF, 0, 0, 0, kU},                      // most of a step
    {Op::fi, 0, 0x7FFFFC00, 0, 0, 0x7FFFFC00, kD},                      // the estimate of 1 / 0
    {Op::fi, 0x3F800000, 0x00000400, 0, 0, 0, kD},                      // an estimate that is denormal
    {Op::csflt, 1, 0, 0, 28, 0, kU},                                    // 1 * 2^-127
    {Op::csflt, 0xFFFFFFFF, 0, 0, 28, 0, kU},
    {Op::csflt, 2, 0, 0, 28, 0x00800000, 0},
    {Op::csflt, 0, 0, 0, 28, 0, 0},
    {Op::csflt, 0x80000000, 0, 0, 155, 0xCF000000, 0},
    {Op::cuflt, 1, 0, 0, 28, 0, kU},
    {Op::cuflt, 0xFFFFFFFF, 0, 0, 155, 0x4F7FFFFF, 0},                  // digits are lost, and no flag says so
    {Op::cuflt, 0x10000000, 0, 0, 255, 0x7F800000, kD},                 // scales no assembler writes: 2^128
    {Op::cuflt, 0x20000000, 0, 0, 255, 0x7FFFFFFF, kO},
};
SPURegister everywhere(uint32_t v) { return spu_from(spu_all32(v)); }
bool is_conversion(Op op) { return op == Op::csflt || op == Op::cuflt; }

void rows_of(const std::vector<Case>& all) {
    const uint32_t before = spu_host_mode_enter();
    for (const Case& c : all) for (const Row& row : kRows) {
        if (row.op != c.op) continue;
        const uint32_t calm = is_conversion(row.op) ? 0 : 0x3F800000;   // for the other words: with 1 in all operands nothing happens, nor with the integer 0
        for (uint32_t n = 0; n < 4; ++n) {
            SPURegister a = everywhere(calm), b = a, t = a, r{}, f{};
            spu_set_word(a, n, row.a), spu_set_word(b, n, row.b), spu_set_word(t, n, row.c);
            c.run(r, f, a, b, t, row.i8);
            CHECK_EQ(spu_word(r, n), row.result);
            for (uint32_t k = 0; k < 4; ++k) CHECK_EQ(spu_word(f, k), k == n ? row.flags : 0u);
            Quad want, want_f;                                          // the reference has to know these rows as well
            c.want(want, want_f, reference::quad(a), reference::quad(b), reference::quad(t), row.i8);
            CHECK(same(reference::reg(want), r) && same(reference::reg(want_f), f));
        }
    }
    spu_host_mode_leave(before);
}
}  // namespace

TEST_CASE(rows) { rows_of(noting_cases()); }
TEST_CASE(rows_by_integers) { rows_of(exact_noting_cases()); }

// 1 / 0 and 1 / sqrt(0): one bit for each word, all in the last word of FPSCR. The document gives the estimates no other flag, whatever they are made of.
TEST_CASE(division_by_zero) {
    const uint32_t zeros[] = {0, 0x80000000, 1, 0x807FFFFF}, others[] = {0x3F800000, 0x00800000, 0x7F800000, 0xFFFFFFFF, 0x80800000};
    for (const Case& c : noting_cases()) {
        if (c.op != Op::frest && c.op != Op::frsqest) continue;
        for (uint32_t n = 0; n < 4; ++n) {
            for (const uint32_t x : zeros) {
                SPURegister a = everywhere(0x3F800000), r{}, f{};
                spu_set_word(a, n, x);
                c.run(r, f, a, a, a, 0);
                CHECK_EQ(spu_word(f, 3), 0x800u >> n);
                CHECK(!spu_word(f, 0) && !spu_word(f, 1) && !spu_word(f, 2));
            }
            for (const uint32_t x : others) {
                SPURegister a = everywhere(0x3F800000), r{}, f{};
                spu_set_word(a, n, x);
                c.run(r, f, a, a, a, 0);
                CHECK(same(f, SPURegister{}));
            }
        }
    }
}

// What was there stays, also the rounding of the doubles and their flags.
TEST_CASE(they_stay) {
    const SPURegister full = everywhere(0xFFFFFFFF), one = everywhere(0x3F800000), largest = everywhere(0x7FFFFFFF);
    SPURegister f{};
    spu_fscrwr(f, full);
    const SPURegister before = f;
    const uint32_t host = spu_host_mode_enter();
    for (const Case& c : noting_cases()) for (const SPURegister* x : {&one, &largest}) { SPURegister r{}; c.run(r, f, *x, *x, *x, 155); }
    spu_host_mode_leave(host);
    CHECK(same(f, before));
}

// The table and the functions agree on who has flags, and operands at random, as test_ops.cpp takes them, show each flag there is to see.
TEST_CASE(who_has_which) {
    size_t noting = 0;
    for (size_t n = 1; n < isa::kOps; ++n) noting += isa::notes(Op(n));
    CHECK_EQ(noting_cases().size(), noting);
    CHECK_EQ(exact_noting_cases().size(), noting);
    for (const Case& c : noting_cases()) {
        CHECK(isa::notes(c.op));
        Random random(uint64_t(c.op) + 3);
        const std::vector<int32_t> n = numbers(c);
        uint32_t seen[4] = {}, calm = 0;
        for (int k = 0; k < 4000; ++k) {
            const SPURegister a = random.register_of(is_single(c), false), b = random.register_of(is_single(c), false), t = random.register_of(is_single(c), false);
            Quad r, f;
            c.want(r, f, reference::quad(a), reference::quad(b), reference::quad(t), n[random.below(uint32_t(n.size()))]);
            for (int w = 0; w < 4; ++w) { const uint32_t flags = reference::get<uint32_t>(f, w); seen[w] |= flags; calm += !flags; }
        }
        const bool estimate = c.op == Op::frest || c.op == Op::frsqest;
        for (int w = 0; w < 4; ++w) CHECK_EQ(seen[w], estimate ? w == 3 ? 0xF00u : 0u : c.op == Op::fi ? 3u : 7u);        // an estimate is never larger than the largest number
        CHECK(calm > 4000);                                             // and most words show nothing
    }
}

TEST_MAIN_BEGIN
RUN(rows);
RUN(rows_by_integers);
RUN(division_by_zero);
RUN(they_stay);
RUN(who_has_which);
TEST_MAIN_END
