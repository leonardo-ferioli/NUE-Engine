// Results that others saw on the console, so that the model is not the only judge: what Andrew Church's test of the 750CL expects of the paired singles (ppc750cl.s, "No
// copyright is claimed on this file"; it ran without a failure on a Wii U). Then what takes more than one instruction to see.
#include "paired/harness.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::ppc::test {
namespace {
using tool::Op;
constexpr uint64_t kOne = 0x3FF0000000000000, kTwo = 0x4000000000000000, kThree = 0x4008000000000000, kHalf = 0x3FE0000000000000, kOneAndHalf = 0x3FF8000000000000, k2to22 = 0x4150000000000000;
constexpr uint64_t kMax = 0x47EFFFFFE0000000, kHuge = 0x7FEFFFFFFFFFFFFF, k2to127 = 0x47E0000000000000, k2to128 = 0x47F0000000000000;       // the largest single, the largest double
constexpr uint64_t kQuiet = 0x7FFA000000000000, kSignalling = 0xFFF4000000000000, kQuieted = 0xFFFC000000000000;
constexpr uint64_t kThird4 = 0x3FF5555555555555, kThird4Up = 0x3FF5555560000000, kThird4Cut = 0x3FF5555540000000, kBelowTwo = 0x3FFFFFFFE0000000;
constexpr uint64_t kTiny = 0x36A0000000000000, kSmallest = 0x3810000000000000;                                                              // the smallest single, the smallest that is not denormal

enum When : uint8_t { Always, Once, IfExact };                          // Once: not when a sum is rounded twice. IfExact: a first half that is no single
struct Known { Op op; uint64_t a[2], c[2], b[2]; uint32_t mode; uint64_t result[2]; When when; };
const Known kKnown[] = {
    {Op::ps_merge00, {0, kOne}, {}, {kTwo, kThree}, 0, {0, kTwo}, Always},
    {Op::ps_merge01, {0, kOne}, {}, {kTwo, kThree}, 0, {0, kThree}, Always},
    {Op::ps_merge10, {0, kOne}, {}, {kTwo, kThree}, 0, {kOne, kTwo}, Always},
    {Op::ps_merge11, {0, kOne}, {}, {kTwo, kThree}, 0, {kOne, kThree}, Always},
    {Op::ps_merge01, {kSignalling, kSignalling}, {}, {kSignalling, kSignalling}, 0, {kSignalling, kSignalling}, Always},
    {Op::ps_merge00, {kThird4, 0}, {}, {kThird4, 0}, 0, {kThird4Up, kThird4Cut}, IfExact},                                                  // one half is rounded, the other cut
    {Op::ps_merge00, {kHuge, 0}, {}, {kHuge, 0}, 0, {kInfinity, kMax}, IfExact},
    {Op::ps_merge00, {1, 0}, {}, {1, 0}, 0, {0, kSmallest}, IfExact},
    {Op::ps_mr, {}, {}, {kTwo, kThree}, 0, {kTwo, kThree}, Always},
    {Op::ps_mr, {}, {}, {kTiny, kTiny}, 0, {kTiny, kTiny}, Always},
    {Op::ps_mr, {}, {}, {kSignalling, kSignalling}, 0, {kSignalling, kSignalling}, Always},
    {Op::ps_mr, {}, {}, {kThird4, 0}, 0, {kThird4Up, 0}, IfExact},
    {Op::ps_neg, {}, {}, {kTwo, kThree}, 0, {kTwo | kSign, kThree | kSign}, Always},
    {Op::ps_neg, {}, {}, {kTiny, kTiny}, 0, {kTiny | kSign, kTiny | kSign}, Always},
    {Op::ps_neg, {}, {}, {kQuiet, kSignalling}, 0, {kQuiet | kSign, kSignalling & ~kSign}, Always},
    {Op::ps_neg, {}, {}, {0, kSign}, 0, {kSign, 0}, Always},
    {Op::ps_neg, {}, {}, {kThird4, 0}, 0, {kThird4Up | kSign, kSign}, IfExact},
    {Op::ps_abs, {}, {}, {kTwo | kSign, kThree}, 0, {kTwo, kThree}, Always},
    {Op::ps_abs, {}, {}, {kThird4 | kSign, kSign}, 0, {kThird4Up, 0}, IfExact},
    {Op::ps_nabs, {}, {}, {kTwo, kThree | kSign}, 0, {kTwo | kSign, kThree | kSign}, Always},
    {Op::ps_add, {kSignalling, kMax}, {}, {k2to22, kMax}, 0, {kQuieted, kInfinity}, Always},
    {Op::ps_add, {kOne | 1, 0}, {}, {kOne | kSign, kOne | kSign}, 0, {0x3CB0000000000000, kOne | kSign}, IfExact},
    {Op::ps_add, {kMax | kSign, kMax | kSign}, {}, {k2to128, 0}, 0, {0x4670000000000000, kMax | kSign}, IfExact},
    {Op::ps_add, {0x3FFFFFFFFFFFFFFF, 0}, {}, {0x3CB0000000000000, 0}, 1, {kTwo, 0}, IfExact},
    {Op::ps_sum0, {kOne, kSignalling}, {kSignalling, 0}, {kSignalling, kTwo}, 0, {kThree, 0}, Always},                                      // NaNs in the halves that are not used
    {Op::ps_sum0, {kInfinity, kSignalling}, {kSignalling, kOne}, {kSignalling, kInfinity | kSign}, 0, {kDefaultNaN, kOne}, Always},
    {Op::ps_sum0, {kOne | 1, 0}, {kOne, kOne}, {kOne | kSign, kOne | kSign}, 0, {0x3CB0000000000000, kOne}, IfExact},
    {Op::ps_sum1, {kOne, kSignalling}, {0, kSignalling}, {kSignalling, kTwo}, 0, {0, kThree}, Always},
    {Op::ps_sum1, {kOne, kOne}, {kThird4, 0}, {kOne | kSign, kOne | kSign}, 0, {kThird4Up, 0}, IfExact},
    {Op::ps_sum1, {kOne, kOne}, {kHuge, 0}, {kOne | kSign, kOne | kSign}, 0, {kInfinity, 0}, IfExact},
    {Op::ps_sum1, {kOne, kOne}, {0x4000000018000000, 0}, {kOne, kOne}, 1, {kTwo, kTwo}, IfExact},                                           // C is a value here and not a factor
    {Op::ps_mul, {kSignalling, kMax}, {k2to22, kTwo}, {}, 0, {kQuieted, kInfinity}, Always},
    {Op::ps_mul, {k2to128, 0}, {kHalf, 0}, {}, 0, {k2to127, 0}, IfExact},
    {Op::ps_mul, {kHalf, 0}, {k2to128, 0}, {}, 0, {k2to127, 0}, IfExact},
    {Op::ps_mul, {kThird4, 0}, {kOneAndHalf, 0}, {}, 2, {kTwo, 0}, IfExact},
    {Op::ps_mul, {kThird4 + 1, 0}, {kOneAndHalf, 0}, {}, 1, {kTwo, 0}, IfExact},
    {Op::ps_mul, {kOneAndHalf, 0}, {kThird4 + 1, 0}, {}, 1, {kBelowTwo, 0}, IfExact},                                                       // C has 25 bits
    {Op::ps_mul, {kOneAndHalf, 0}, {0x3FF5555554000000, 0}, {}, 2, {kTwo, 0}, IfExact},
    {Op::ps_mul, {kOneAndHalf, 0}, {0x3FF5555550000000, 0}, {}, 1, {kBelowTwo, 0}, IfExact},
    {Op::ps_mul, {kOneAndHalf, 0}, {0x3FF5555558000000, 0}, {}, 1, {kTwo, 0}, IfExact},
    {Op::ps_mul, {kHuge, 0}, {kHuge, 0}, {}, 0, {kInfinity, 0}, IfExact},
    {Op::ps_mul, {1, 0}, {kHuge, 0}, {}, 0, {0x3CD0000000000000, 0}, IfExact},
    {Op::ps_mul, {1 | kSign, 0}, {kHuge, 0}, {}, 0, {0xBCD0000000000000, 0}, IfExact},
    {Op::ps_mul, {0x7FE0000000000000, 0}, {0x0000000003FFFFFF, 0}, {}, 1, {0x3E60000000000000, 0}, IfExact},
    {Op::ps_mul, {0x7FE0000000000000, 0}, {0x0000000001FFFFFF, 0}, {}, 1, {0x3E4FFFFFE0000000, 0}, IfExact},
    {Op::ps_mul, {kInfinity, kInfinity}, {1, kOne}, {}, 0, {kInfinity, kInfinity}, IfExact},
    {Op::ps_mul, {kOne, kOne}, {0xFFFFFFFFFFFFFFFF, 0}, {}, 0, {0xFFFFFFFFE0000000, 0}, IfExact},
    {Op::ps_muls0, {kOne, kMax}, {kTwo, kSignalling}, {}, 0, {kTwo, kInfinity}, Always},
    {Op::ps_muls0, {kOne, kMax}, {kSignalling, kTwo}, {}, 0, {kQuieted, kQuieted}, Always},
    {Op::ps_muls1, {kOne, kMax}, {kSignalling, kTwo}, {}, 0, {kTwo, kInfinity}, Always},
    {Op::ps_muls1, {kOne, kMax}, {kTwo, kSignalling}, {}, 0, {kQuieted, kQuieted}, Always},
    {Op::ps_div, {kSignalling, kMax}, {}, {k2to22, kHalf}, 0, {kQuieted, kInfinity}, Always},
    {Op::ps_div, {0, kInfinity}, {}, {0, kInfinity}, 0, {kDefaultNaN, kDefaultNaN}, Always},
    {Op::ps_madd, {kSignalling, kMax}, {k2to22, kTwo}, {0, kOne}, 0, {kQuieted, kInfinity}, Always},
    {Op::ps_madd, {kThird4Up, kThird4Up}, {kOneAndHalf, kOneAndHalf}, {0, 0}, 2, {0x4000000020000000, 0x4000000020000000}, Always},         // the product is not rounded
    {Op::ps_madd, {kThird4Up, kThird4Up}, {kOneAndHalf, kOneAndHalf}, {0xBE70000000000000, 0xBE70000000000000}, 2, {kTwo, kTwo}, Always},
    {Op::ps_madd, {kMax, kMax}, {kTwo, kTwo}, {kMax | kSign, kMax | kSign}, 0, {kMax, kMax}, Always},
    {Op::ps_madd, {kTwo, kTwo}, {kMax, kMax}, {kMax | kSign, kMax | kSign}, 0, {kMax, kMax}, Always},
    {Op::ps_madd, {0x47DFE02000000000, 0x47DFE02000000000}, {0x3FF0100000000000, 0x3FF0100000000000}, {kTiny, kTiny}, 0, {0x47E0000020000000, 0x47E0000020000000}, Once},
    {Op::ps_madd, {kThird4, 0}, {kOneAndHalf, 0}, {0x3CA0000000000000, 0}, 1, {kTwo, 0}, IfExact},
    {Op::ps_madd, {kOneAndHalf, 0}, {kThird4, 0}, {0x3CA0000000000000, 0}, 1, {kBelowTwo, 0}, IfExact},
    {Op::ps_madd, {kOne, kOne}, {kMax | kSign, kMax | kSign}, {k2to128, 0}, 0, {0x4670000000000000, kMax | kSign}, IfExact},
    {Op::ps_madd, {kHuge, 0}, {kOne, kOne}, {kHuge | kSign, 0}, 0, {0, 0}, IfExact},
    {Op::ps_madd, {kOne, kOne}, {kHuge, 0}, {kHuge | kSign, 0}, 0, {kInfinity, 0}, IfExact},
    {Op::ps_madd, {kHalf, 0}, {kHuge, 0}, {kHuge | kSign, 0}, 0, {kInfinity | kSign, 0}, IfExact},
    {Op::ps_madd, {1, 0}, {1, 0}, {kSmallest | kSign, kSmallest | kSign}, 0, {kSmallest | kSign, kSmallest | kSign}, IfExact},
    {Op::ps_madd, {kTiny, kTiny}, {kOneAndHalf, kOneAndHalf}, {1 | kSign, 0}, 0, {kTiny, 0x36B0000000000000}, IfExact},
    {Op::ps_madds0, {kOne, kMax}, {kTwo, kSignalling}, {kOne, kMax}, 0, {kThree, kInfinity}, Always},
    {Op::ps_madds0, {kOne, kMax}, {kSignalling, kTwo}, {kOne, kMax}, 0, {kQuieted, kQuieted}, Always},
    {Op::ps_madds1, {kOne, kMax}, {kSignalling, kTwo}, {kOne, kMax}, 0, {kThree, kInfinity}, Always},
    {Op::ps_madds1, {kOne, kMax}, {kTwo, kSignalling}, {kOne, kMax}, 0, {kQuieted, kQuieted}, Always},
    {Op::ps_msub, {kSignalling, kMax}, {k2to22, kTwo}, {0, kOne}, 0, {kQuieted, kInfinity}, Always},
    {Op::ps_nmadd, {kSignalling, kMax}, {k2to22, kTwo}, {0, kOne}, 0, {kQuieted, kInfinity | kSign}, Always},                               // the sign of the NaN stays
    {Op::ps_nmsub, {kSignalling, kMax}, {k2to22, kTwo}, {0, kOne}, 0, {kQuieted, kInfinity | kSign}, Always},
    {Op::ps_sel, {kTwo, 0}, {kOne, kTwo}, {0, 0}, 0, {kOne, kTwo}, Always},
    {Op::ps_sel, {kSign, kOne | kSign}, {kOne, 0}, {0, kTwo}, 0, {kOne, kTwo}, Always},                                                     // -0 counts as 0
    {Op::ps_sel, {kQuiet, kSignalling}, {0, 0}, {kOne, kTwo}, 0, {kOne, kTwo}, Always},
    {Op::ps_res, {}, {}, {kSignalling, kTiny}, 0, {kQuieted, kMax}, Always},
    {Op::ps_rsqrte, {}, {}, {kSignalling, kTwo}, 0, {kQuieted, 0x3FE69FA000000000}, Always},
    {Op::ps_rsqrte, {}, {}, {kHuge, kOne}, 0, {0x1FF0000820000000, 0x3FEFFE8000000000}, Always},                                            // the exponent of a double, the fraction of a single
    {Op::ps_rsqrte, {}, {}, {1, kOne}, 0, {0x617FFE8000000000, 0x3FEFFE8000000000}, Always},
};

const tool::Insn* first_of(Op op) {                                     // the instruction of list.hpp whose result lies apart from its operands
    static tool::Insn i;
    const PairedGuest& g = guest();
    for (size_t n = 0; n < g.words.size(); ++n) if (i = g.insn(n); i.op == op) return &i;
    CHECK(false);
    return nullptr;
}
bool estimate(Op op) { return op == Op::ps_res || op == Op::ps_rsqrte; }
bool moves(Op op) { return op == Op::ps_merge00 || op == Op::ps_merge01 || op == Op::ps_merge10 || op == Op::ps_merge11 || op == Op::ps_mr || op == Op::ps_neg || op == Op::ps_sel; }

// The words of singles in and out, both halves alike: ppc750cl.s.
struct Pair { uint32_t in, out; };
const Pair kRes[] = {{0x40000000, 0x3EFFF800}, {0xC0000000, 0xBEFFF800}, {0x7F7FFFFF, 0x00200020}, {0xFF7FFFFF, 0x80200020}, {0x00000001, 0x7F7FFFFF}, {0x80000001, 0xFF7FFFFF},
    {0x001FFFFF, 0x7F7FFFFF}, {0x801FFFFF, 0xFF7FFFFF}, {0x00200000, 0x7F7FF800}, {0x80200000, 0xFF7FF800}};
const Pair kRsqrte[] = {{0x40000000, 0x3F34FD00}, {0x40800000, 0x3EFFF400}, {0x7F7FFFFF, 0x1F800041}, {0x00800000, 0x5EFFF400}, {0x00000001, 0x64B4FD00}};

void estimates() {
    PairedGuest& g = guest();
    const auto both = [&](Op op, double value) {
        g.ctx.f4.f64 = g.ctx.f4.ps1 = value;
        g.call(first_of(op)->address);
        CHECK_EQ(g.ctx.f3.u64, g.ctx.f3.ps1_u64);
        return g.ctx.f3.f64;
    };
    if (!kFast) {
        for (const Pair& p : kRes) CHECK_EQ(ppc_to_single(both(Op::ps_res, ppc_from_single(p.in))), p.out);
        for (const Pair& p : kRsqrte) CHECK_EQ(ppc_to_single(both(Op::ps_rsqrte, ppc_from_single(p.in))), p.out);
        return;
    }
    for (int k = 0; k < 2000; ++k) {                                    // exact_estimates = false: better than the console's
        const double v = double(std::ldexp(1.0f + float(noise() & 0x7FFFFF) * 0x1p-23f, int(noise() % 60) - 30));
        CHECK(std::fabs(both(Op::ps_res, v) * v - 1) < 0x1p-23);
        const double root = both(Op::ps_rsqrte, v);
        CHECK(std::fabs(root * root * v - 1) < 0x1p-22);
    }
}
}  // namespace

void known_results() {
    PairedGuest& g = guest();
    int tried = 0;
    for (const Known& k : kKnown) {
        if ((k.when == IfExact && !kExact) || (k.when == Once && kFast) || (estimate(k.op) && kFast)) continue;
        ++tried;
        const tool::Insn i = *first_of(k.op);
        Floats before;
        before.fpscr = k.mode;
        for (int h = 0; h < 2; ++h) { before.f[i.rc()][h] = k.c[h]; before.f[i.rb()][h] = k.b[h]; before.f[i.ra()][h] = k.a[h]; }
        Floats expected = before;
        Match match[2];
        for (int h = 0; h < 2; ++h) {
            expected.f[i.rd()][h] = k.result[h];
            match[h] = is_nan(k.result[h]) && !kExact && !moves(k.op) ? Match::AnyNaN : Match::Bits;
        }
        put(g.ctx, before);
        g.call(i.address);
        ++nue_test::checks();
        if (const Floats found = get(g.ctx); !same(expected, found, i.rd(), match)) report(i, before, expected, found);
    }
    rest_mode();
    CHECK(tried > (kExact ? 70 : 30));
    // Copying a signalling NaN in ps_sum0 and ps_sum1 is no arithmetic: every bit of it arrives, with any options.
    Floats s;
    s.f[4][0] = kOne;
    s.f[5][0] = s.f[5][1] = kSignalling;
    s.f[6][1] = kTwo;
    put(g.ctx, s);
    g.call(first_of(Op::ps_sum0)->address);
    CHECK_EQ(g.ctx.f3.u64, kThree);
    CHECK_EQ(g.ctx.f3.ps1_u64, kSignalling);
    g.call(first_of(Op::ps_sum1)->address);
    CHECK_EQ(g.ctx.f3.u64, kSignalling);
    CHECK_EQ(g.ctx.f3.ps1_u64, kThree);
    // A comparison takes the first half with all its bits.
    for (const auto& [b, bits] : {std::pair{kThird4, 2u}, std::pair{kThird4Cut, 4u}, std::pair{kThird4Up, 8u}}) {
        s = {};
        s.f[4][0] = kThird4;
        s.f[4][1] = kOne;
        s.f[5][0] = b;
        s.f[5][1] = kOne;
        put(g.ctx, s);
        g.call(first_of(Op::ps_cmpu0)->address);
        CHECK_EQ(g.ctx.cr0.get(), bits);
        g.call(first_of(Op::ps_cmpu1)->address);
        CHECK_EQ(g.ctx.cr0.get(), 2u);
    }
    estimates();
}

// What scalar instructions do to the second half: a single goes to both (Fill), a double and a move leave it.
void the_second_half() {
    PairedGuest& g = guest();
    g.ctx.r4.u64 = 16;
    for (const uint32_t w : {0x3F800000u, 0xC0490FDBu, 0x00000001u, 0x80000001u, 0x7F800000u, 0x7FD00000u, 0xFFA00000u, 0u}) {
        ppc_store_frame<uint32_t>(g.memory, 16, w);
        ppc_store_frame<uint32_t>(g.memory, 20, ~w);
        g.ctx.f3.u64 = g.ctx.f3.ps1_u64 = noise();
        g.call("lfs_fill");
        CHECK_EQ(ppc_load_frame<uint32_t>(g.memory, 20), w);
    }
    g.ctx.f1.u64 = kOne;
    g.ctx.f1.ps1_u64 = kHalf;
    g.ctx.f2.u64 = kTwo;
    g.ctx.f2.ps1_u64 = kHalf;
    g.call("fadds_fill");
    CHECK_EQ(g.ctx.f3.u64, kThree);
    CHECK_EQ(g.ctx.f3.ps1_u64, kThree);
    g.ctx.f3.ps1_u64 = kHalf;
    ppc_store_frame<uint64_t>(g.memory, 16, kThird4);
    g.call("lfd_keeps");
    CHECK_EQ(g.ctx.f3.u64, kThird4);
    CHECK_EQ(g.ctx.f3.ps1_u64, kHalf);
    g.call("fmr_keeps");
    CHECK_EQ(g.ctx.f3.u64, kOne);
    CHECK_EQ(g.ctx.f3.ps1_u64, kHalf);
}

// A product of matrices as the consoles' libraries write it, element by element on integers.
void matrix_product() {
    PairedGuest& g = guest();
    const auto element = [] { const uint64_t r = noise(); return (r & kSign) | (1013 + (r >> 55 & 15)) << 52 | (r & 0x000FFFFFE0000000ull); };
    for (int k = 0; k < 500; ++k) {
        uint64_t left[4][4], right[4][4];
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column) {
                left[row][column] = element();
                right[row][column] = element();
                PPCFRegister &l = g.ctx.f[1 + 2 * row + column / 2], &r = g.ctx.f[20 + 2 * row + column / 2];
                (column & 1 ? l.ps1_u64 : l.u64) = left[row][column];
                (column & 1 ? r.ps1_u64 : r.u64) = right[row][column];
            }
        g.call("matrix");
        for (int row = 0; row < 4; ++row)
            for (int column = 0; column < 4; ++column) {
                Soft s, wide;
                s.single = true;
                uint64_t sum = s.multiply(right[0][column], left[row][0]);
                for (int n = 1; n < 4; ++n) sum = kFast ? s.round(wide.multiply_add(right[n][column], left[row][n], sum, false)) : s.multiply_add(right[n][column], left[row][n], sum, false);
                const PPCFRegister& to = g.ctx.f[10 + 2 * row + column / 2];
                CHECK_EQ(column & 1 ? to.ps1_u64 : to.u64, sum);
            }
    }
}

void rounding_modes_in_a_row() {
    PairedGuest& g = guest();
    for (int twice = 0; twice < 2; ++twice) {
        const uint64_t a[2] = {kThird4Up, 0x3FF0000020000000}, b[2] = {0x3FF0000020000000, 0xBFF5555560000000};
        g.ctx.f1.u64 = a[0]; g.ctx.f1.ps1_u64 = a[1];
        g.ctx.f2.u64 = b[0]; g.ctx.f2.ps1_u64 = b[1];
        g.call("two_modes");
        const PPCFRegister* const found[2] = {&g.ctx.f3, &g.ctx.f4};
        for (int n = 0; n < 2; ++n) {
            Soft s;
            s.single = true;
            s.mode = 2 + n;
            CHECK_EQ(found[n]->u64, s.multiply(a[0], b[0]));
            CHECK_EQ(found[n]->ps1_u64, s.multiply(a[1], b[1]));
        }
        CHECK(g.ctx.f3.u64 != g.ctx.f4.u64);
    }
}

void locked_cache() {                                                   // dcbz_l below slow_above; the hook of the bridge is in quantized/
    PairedGuest& g = guest();
    for (const char* name : {"dcbz_l", "dcbz_l_0"}) {
        std::memset(g.memory, 0xEE, sizeof g.memory);
        g.ctx.r4.u64 = 64;
        g.ctx.r5.u64 = 69;
        g.call(name);
        const uint32_t block = name[6] ? 64 : 128;                      // with rA = 0 the address is r5 alone
        bool right = true;
        for (uint32_t n = 0; n < sizeof g.memory; ++n) right &= g.memory[n] == (n - block < 32 ? 0 : 0xEE);
        CHECK(right);
    }
}

}  // namespace nue::legacy::ppc::test
