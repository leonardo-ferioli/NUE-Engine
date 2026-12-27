// Programs with floating point, from the assembler through nue_sh_recomp and the compiler (make_fpu.cpp has them). What single instructions do is in test_fpu_cases.cpp; here they stand together: a program that changes the
// rounding, functions entered in every mode, a callee that leaves another mode behind, both banks, matrices. The guest is compiled with SH_CHECK_MODES: code that was written for one mode and runs in another ends the test.
#include "fpu_programs.h"
#include "fpu_fast.h"

#include "fpu_machine.hpp"

using namespace nue::legacy::sh::test;

namespace {

constexpr uint32_t kUsual = kFpscrDn, kConsole = kFpscrDn | 1;
constexpr uint32_t kOne = 0x3F800000u;

struct Guest : FpuMachine {
    Guest() : FpuMachine(NUE_GUEST_DIR_fpu_programs "/fpu_programs.nshp", fpu_module) {
        for (uint32_t n = 0; n < 16; ++n) { ctx.fr[n] = 0x7F800100u + n; ctx.xf[n] = 0xFF800200u + n; }                // no numbers: whoever takes them for some changes their bits
        for (uint32_t n = 0; n < 64; ++n) word(kFpuData + 4 * n, 0x7F900000u + n);
    }
    uint32_t data(uint32_t n) const { return 0x7F900000u + n; }  // what the word n of kFpuData is
};
uint32_t bits(float v) { uint32_t b; std::memcpy(&b, &v, 4); return b; }

// The same programs, compiled with SH_FTRV_FAST.
struct FastGuest : FpuMachine {
    FastGuest() : FpuMachine(NUE_GUEST_DIR_fpu_fast "/fpu_fast.nshp", fast_module) {}
};

// Small whole numbers, so that every sum is exact: the test adds them up itself. Column by column, as the chip has a matrix.
void transform_small_numbers(FpuMachine& g) {
    const int matrix[16] = {2, -3, 5, 0, 7, 11, -13, 0, 17, 0, 19, 0, 100, 200, -300, 1};
    const int in[5][4] = {{1, 0, 0, 0}, {0, 1, 0, 1}, {3, -4, 5, 1}, {-8, 9, 10, 2}, {0, 0, 0, 0}};
    for (uint32_t n = 0; n < 16; ++n) g.word(kFpuData + 4 * n, bits(float(matrix[n])));
    for (uint32_t v = 0; v < 5; ++v) for (uint32_t n = 0; n < 4; ++n) g.word(kFpuData + 0x100 + 16 * v + 4 * n, bits(float(in[v][n])));
    g.word(kFpuData + 0x250, 0x12345678u);
    g.ctx.r[4] = kFpuData;
    g.ctx.r[5] = kFpuData + 0x100;
    g.ctx.r[6] = kFpuData + 0x200;
    g.ctx.r[7] = 5;
    g.call("transform");
    for (uint32_t v = 0; v < 5; ++v) for (uint32_t n = 0; n < 4; ++n) {
        int sum = 0;
        for (uint32_t k = 0; k < 4; ++k) sum += matrix[n + 4 * k] * in[v][k];
        CHECK_EQ(g.word(kFpuData + 0x200 + 16 * v + 4 * n), bits(float(sum)));                                          // a sum of nothing is + 0
    }
    CHECK_EQ(g.word(kFpuData + 0x250), 0x12345678u);
}

}  // namespace

TEST_CASE(rounding) {
    Guest g;
    for (uint32_t fpscr : {0u, 1u, kUsual, kConsole}) {
        const bool zero = (fpscr & 1) != 0;
        g.ctx.fpscr = fpscr;
        g.ctx.r[4] = 3;
        g.ctx.r[5] = 1;
        g.call("quotient");
        CHECK_EQ(g.ctx.fr[0], zero ? 0x3EAAAAAAu : 0x3EAAAAABu);
        g.ctx.r[5] = uint32_t(-1);
        g.call("quotient");
        CHECK_EQ(g.ctx.fr[0], zero ? 0xBEAAAAAAu : 0xBEAAAAABu);
        g.ctx.fpscr = fpscr | kFpscrPr;
        g.ctx.r[4] = 10;
        g.ctx.r[5] = 1;
        g.call("quotient");
        CHECK_EQ(g.ctx.fr[0], 0x3FB99999u);                      // 0.1, as a double
        CHECK_EQ(g.ctx.fr[1], zero ? 0x99999999u : 0x9999999Au);
        CHECK_EQ(g.ctx.fpscr, fpscr | kFpscrPr);
        volatile float one = 1, three = 3;
        volatile float third = one / three;                      // the host computes as it always does
        CHECK_EQ(bits(third), 0x3EAAAAABu);
    }
}

TEST_CASE(a_program_that_changes_the_rounding) {
    Guest g;
    g.ctx.r[4] = 3;
    g.ctx.r[5] = 1;
    for (uint32_t outside : {kUsual, kConsole}) for (uint32_t inside : {0u, 1u, kUsual, kConsole}) {
        g.ctx.fpscr = outside;
        g.ctx.r[6] = inside;
        g.call("quotient_in");
        CHECK_EQ(g.ctx.fr[0], inside & 1 ? 0x3EAAAAAAu : 0x3EAAAAABu);
        CHECK_EQ(g.ctx.fpscr, outside);
        CHECK_EQ(g.ctx.r[15], kFpuStack);
        g.call("quotient");
        CHECK_EQ(g.ctx.fr[0], outside & 1 ? 0x3EAAAAAAu : 0x3EAAAAABu);
    }
}

TEST_CASE(comparisons) {
    constexpr uint32_t kTwo = 0x40000000u, kInfinity = 0x7F800000u, kChipNan = 0x7FBFFFFFu, kHostNan = 0x7FC00000u, kMinusZero = 0x80000000u, kTiny = 0x00000001u;
    const struct { uint32_t a, b, equal, above, below; } rows[] = {
        {kOne, kOne, 1, 0, 0}, {kOne, kTwo, 0, 0, 1}, {kTwo, kOne, 0, 1, 0}, {0, kMinusZero, 1, 0, 0}, {kInfinity, kInfinity, 1, 0, 0}, {kInfinity | kMinusZero, kOne, 0, 0, 1},
        {kChipNan, kOne, 0, 0, 0}, {kOne, kChipNan, 0, 0, 0}, {kHostNan, kHostNan, 0, 0, 0}, {kChipNan, kInfinity, 0, 0, 0}, {kTiny, 0, 1, 0, 0},                                          // DN: the last one is zero
    };
    Guest g;
    g.ctx.fpscr = kConsole;
    for (const auto& row : rows) {
        g.ctx.fr[0] = row.a;
        g.ctx.fr[1] = row.b;
        g.call("compare");
        CHECK_EQ(g.ctx.r[0], row.equal);
        CHECK_EQ(g.ctx.r[1], row.above);
        CHECK_EQ(g.ctx.r[2], row.below);
        CHECK_EQ(g.ctx.fr[0], row.a);
    }
    g.ctx.fpscr = 0;                                             // without DN it is a number
    g.ctx.fr[0] = kTiny;
    g.ctx.fr[1] = 0;
    g.call("compare");
    CHECK(g.ctx.r[0] == 0 && g.ctx.r[1] == 1 && g.ctx.r[2] == 0);
}

TEST_CASE(doubles_between_singles) {
    Guest g;
    g.word(kFpuData, kOne);
    g.word(kFpuData + 4, 0x30800000u);                           // 2^-30: a single could not hold the sum
    for (const char* name : {"middle", "middle_from_start"}) {
        g.ctx.fpscr = kConsole;
        g.ctx.r[4] = kFpuData;
        g.call(name);
        CHECK_EQ(g.ctx.fr[0], 0x3FE00000u);
        CHECK_EQ(g.ctx.fr[1], 0x00400000u);                      // 1/2 + 2^-31
        CHECK_EQ(g.ctx.fpscr, kConsole);
        CHECK_EQ(g.ctx.r[4], kFpuData + 8);
    }
    g.ctx.fpscr = kFpscrPr | kFpscrSz;                           // the second one makes its own
    g.ctx.r[4] = kFpuData;
    g.call("middle_from_start");
    CHECK_EQ(g.ctx.fr[1], 0x00400000u);
    CHECK_EQ(g.ctx.fpscr, kConsole);
}

// The callee toggles SZ and returns. In front of each of the two loads it is called once, so one of them is a pair, and which one depends on the mode that the function was entered with.
TEST_CASE(every_mode_and_a_callee_that_changes_it) {
    for (uint32_t mode : {0u, kFpscrSz, kFpscrPr, kFpscrPr | kFpscrSz}) {
        Guest g;
        const Context before = g.ctx;
        g.ctx.fpscr = kConsole | mode;
        g.ctx.r[4] = kFpuData;
        g.call("mixed");
        CHECK_EQ(g.ctx.r[4], kFpuData + 12);
        CHECK_EQ(g.ctx.fpscr, kConsole | mode);
        CHECK_EQ(g.ctx.fr[4], g.data(0));
        const bool second = (mode & kFpscrSz) != 0;
        CHECK_EQ(g.ctx.fr[5], second ? before.fr[5] : g.data(1));
        CHECK_EQ(g.ctx.fr[8], second ? g.data(1) : g.data(2));
        CHECK_EQ(g.ctx.fr[9], second ? g.data(2) : before.fr[9]);
        CHECK_EQ(g.ctx.fr[6], before.fr[6]);

        g.ctx.r[4] = kFpuData + 32;
        g.call("mixed_from_start");
        CHECK_EQ(g.ctx.r[4], kFpuData + 44);
        CHECK_EQ(g.ctx.fpscr, kConsole);
        CHECK_EQ(g.ctx.fr[4], g.data(8));
        CHECK_EQ(g.ctx.fr[5], g.data(9));
        CHECK_EQ(g.ctx.fr[8], g.data(10));
        CHECK_EQ(g.ctx.fr[9], second ? g.data(2) : before.fr[9]);
    }
}

TEST_CASE(registers_kept_on_the_stack) {
    for (uint32_t mode : {0u, kFpscrSz}) {
        Guest g;
        const Context before = g.ctx;
        g.ctx.fpscr = kUsual | mode;
        g.call("spill");
        CHECK_EQ(g.ctx.r[15], kFpuStack);
        for (unsigned n = 0; n < 16; ++n) { CHECK_EQ(g.ctx.fr[n], before.fr[n]); CHECK_EQ(g.ctx.xf[n], before.xf[n]); }
        CHECK_EQ(g.word(kFpuStack - 4), before.fr[mode ? 15 : 14]);                                                     // the last register of a pair is at the higher address
        CHECK_EQ(g.word(kFpuStack - 8), before.fr[mode ? 14 : 12]);
    }
}

TEST_CASE(pairs_through_both_banks) {
    Guest g;
    const Context before = g.ctx;
    g.ctx.r[4] = kFpuData;
    g.ctx.r[5] = kFpuData + 0x80;
    g.call("pairs");
    CHECK_EQ(g.ctx.r[4], kFpuData + 16);
    CHECK_EQ(g.ctx.r[5], kFpuData + 0x70);
    for (unsigned k = 0; k < 2; ++k) {
        CHECK_EQ(g.ctx.fr[4 + k], g.data(k));
        CHECK_EQ(g.ctx.xf[4 + k], g.data(2 + k));
        CHECK_EQ(g.ctx.xf[8 + k], g.data(k));
        CHECK_EQ(g.ctx.fr[8 + k], g.data(2 + k));
        CHECK_EQ(g.ctx.fr[10 + k], g.data(2 + k));
        CHECK_EQ(g.ctx.xf[10 + k], g.data(k));
        CHECK_EQ(g.word(kFpuData + 0x78 + 4 * k), g.data(k));    // the first register at the lower address
        CHECK_EQ(g.word(kFpuData + 0x70 + 4 * k), g.data(2 + k));
        CHECK_EQ(g.ctx.fr[6 + k], before.fr[6 + k]);
        CHECK_EQ(g.ctx.xf[6 + k], before.xf[6 + k]);
    }
}

TEST_CASE(the_other_bank) {
    Guest g;
    const Context before = g.ctx;
    g.ctx.fpscr = kConsole;
    g.call("other_bank");
    CHECK_EQ(g.ctx.fpscr, kConsole);
    for (unsigned n = 0; n < 16; ++n) { CHECK_EQ(g.ctx.fr[n], before.fr[n]); CHECK_EQ(g.ctx.xf[n], n == 3 ? kOne : before.xf[n]); }
}

TEST_CASE(store_queues) {
    for (uint32_t mode : {0u, kFpscrSz}) {
        Guest g;
        const Context before = g.ctx;
        g.ctx.fpscr = kConsole | mode;
        g.call("queue");
        uint32_t expected[16] = {};
        expected[2] = before.fr[4];
        if (mode) { expected[3] = before.fr[5]; expected[10] = before.fr[6]; expected[11] = before.fr[7]; }
        else expected[11] = before.fr[6];
        for (unsigned n = 0; n < 16; ++n) CHECK_EQ(g.ctx.sq[n], expected[n]);
        CHECK_EQ(g.ctx.fr[8], before.fr[4]);
        CHECK_EQ(g.ctx.fr[9], mode ? before.fr[5] : before.fr[9]);
        CHECK(g.host.accesses.empty());                          // nothing of it is the console's business
    }
}

TEST_CASE(matrices) {
    for (const char* name : {"load_matrix", "load_matrix_pairs"}) {
        Guest g;
        const Context before = g.ctx;
        g.ctx.fpscr = kConsole;
        g.ctx.r[4] = kFpuData;
        g.call(name);
        CHECK_EQ(g.ctx.fpscr, kConsole);
        CHECK_EQ(g.ctx.r[4], kFpuData + 64);
        for (unsigned n = 0; n < 16; ++n) { CHECK_EQ(g.ctx.xf[n], g.data(n)); CHECK_EQ(g.ctx.fr[n], before.fr[n]); }
    }
    Guest g;
    transform_small_numbers(g);
    FastGuest fast;
    transform_small_numbers(fast);
}

// Where the chip loses something on the way the two forms differ: one is the chip's, the other the exact sum rounded once.
TEST_CASE(the_fast_form_is_another_one) {
    const uint32_t m[4] = {0x3FAA7D7D, 0x3FC74802, 0xBF9F2195, 0xBFFD8E82}, n[4] = {0x3F841F44, 0xBFFF956F, 0x3FF97A41, 0xBFF1A54F};
    Guest exact;
    FastGuest fast;
    for (FpuMachine* g : {static_cast<FpuMachine*>(&exact), static_cast<FpuMachine*>(&fast)}) {
        g->ctx.fpscr = kConsole;
        for (unsigned k = 0; k < 4; ++k) { g->ctx.fr[k] = n[k]; g->ctx.fr[4 + k] = m[k]; }
        g->call("inner_product");
    }
    CHECK_EQ(exact.ctx.fr[3], 0xBED5A25Au);
    CHECK_EQ(fast.ctx.fr[3], 0xBED5A259u);
}

TEST_CASE(the_four_that_are_not_ieee) {
    Guest g;
    g.ctx.fpscr = kConsole;
    for (unsigned n = 0; n < 8; ++n) g.ctx.fr[n] = bits(float(n + 1));
    g.call("inner_product");
    CHECK_EQ(g.ctx.fr[3], bits(70.0f));                          // 1 * 5 + 2 * 6 + 3 * 7 + 4 * 8, in the last element of the vector that is written
    CHECK_EQ(g.ctx.fr[7], bits(8.0f));
    g.ctx.fr[0] = bits(4.0f);
    g.ctx.r[4] = 0xABCD8000u;                                    // half a turn: the upper half does not count
    g.call("wave");
    CHECK_EQ(g.ctx.fr[0], bits(0.5f));
    CHECK_EQ(g.ctx.fr[2], 0u);
    CHECK_EQ(g.ctx.fr[3], 0xBF7FFFFFu);                          // towards zero the cosine is a hair less than - 1
    g.ctx.fpscr = kUsual;
    g.call("wave");
    CHECK_EQ(g.ctx.fr[3], 0xBF800000u);
    // With PR they do nothing.
    g.ctx.fpscr = kConsole | kFpscrPr;
    const Context before = g.ctx;
    g.call("wave");
    g.call("inner_product");
    for (unsigned n = 0; n < 16; ++n) CHECK_EQ(g.ctx.fr[n], before.fr[n]);
}

TEST_MAIN_BEGIN
RUN(rounding);
RUN(a_program_that_changes_the_rounding);
RUN(comparisons);
RUN(doubles_between_singles);
RUN(every_mode_and_a_callee_that_changes_it);
RUN(registers_kept_on_the_stack);
RUN(pairs_through_both_banks);
RUN(the_other_bank);
RUN(store_queues);
RUN(matrices);
RUN(the_fast_form_is_another_one);
RUN(the_four_that_are_not_ieee);
TEST_MAIN_END
