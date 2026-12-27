// Every instruction of the FPU, translated, alone and in a delay slot, in every mode of PR and SZ, where the tool knows the mode and where it does not (fpu_cases.hpp). What moves bits is compared with a second model from
// states made by chance; what computes, with exact arithmetic that was rounded once (fpu_vectors.py).
#include "fpu_rows.h"

#include "fpu_model.hpp"

using namespace nue::legacy::sh::test;

namespace {

struct Chance {
    uint32_t state;
    uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
    uint32_t below(uint32_t n) { return (next() >> 7) % n; }
};

struct Guest : FpuMachine {
    Guest() : FpuMachine(NUE_GUEST_DIR_fpu_rows "/fpu_rows.nshp", rows_module) {}
    const std::vector<FpuCase> cases = all_fpu_cases(kFpuProgram);

    void random_state(Chance& chance) {
        for (uint32_t& v : ctx.r) v = chance.next();
        for (uint32_t* bank : {ctx.fr, ctx.xf}) for (unsigned n = 0; n < 16; ++n) {
            const uint32_t v = chance.next();
            bank[n] = chance.below(3) ? (v & 0x807FFFFFu) | (120 + chance.below(16)) << 23 : v;                         // mostly numbers of an ordinary size; anything now and then
        }
        for (unsigned a : {4u, 6u}) ctx.r[a] = (chance.below(4) ? kFpuData + 0x80 : kFpuDevice) + 8 * chance.below(16);
        ctx.r[0] = 8 * chance.below(8);
        ctx.r[15] = kFpuStack;
        ctx.fpul = chance.next();
        ctx.t = chance.below(2);
        for (uint32_t n = 0; n < FpuState::kWords; ++n) word(kFpuData + 4 * n, chance.next());
        host.accesses.clear();
    }
};

const char* form_name(FpuCase::Form f) { return f == FpuCase::asks ? "asks" : f == FpuCase::slot ? "in a slot" : "known"; }

unsigned complaints = 0;
void print(const char* what, uint32_t got, uint32_t expected) { if (got != expected) std::printf("      %s: %08X, expected %08X\n", what, unsigned(got), unsigned(expected)); }
bool same(const FpuCase& c, const FpuState& got, const FpuState& expected, uint32_t fpscr) {
    ++nue_test::checks();
    const bool ok = got.r == expected.r && got.fr == expected.fr && got.xf == expected.xf && got.fpscr == expected.fpscr && got.fpul == expected.fpul && got.t == expected.t && got.memory == expected.memory &&
                    got.accesses == expected.accesses;
    if (ok) return true;
    ++nue_test::failures();
    if (++complaints > 12) return false;
    std::printf("  FAIL %s, fields %u and %u, %s, at %08X with FPSCR %08X\n", isa::row(c.op).name, unsigned(c.n), unsigned(c.m), form_name(c.form), unsigned(c.address), unsigned(fpscr));
    char what[16];
    for (unsigned n = 0; n < 16; ++n) {
        std::snprintf(what, sizeof what, "r%u", n); print(what, got.r[n], expected.r[n]);
        std::snprintf(what, sizeof what, "fr%u", n); print(what, got.fr[n], expected.fr[n]);
        std::snprintf(what, sizeof what, "xf%u", n); print(what, got.xf[n], expected.xf[n]);
    }
    print("fpscr", got.fpscr, expected.fpscr);
    print("fpul", got.fpul, expected.fpul);
    print("T", got.t, expected.t);
    if (got.memory != expected.memory) std::printf("      the memory is different\n");
    if (got.accesses != expected.accesses) std::printf("      the device saw something else (%zu accesses, expected %zu)\n", got.accesses.size(), expected.accesses.size());
    return false;
}

// What the code in front of the instruction has done when the mode of a case is `known`.
void enter(const FpuCase& c, FpuState& s) {
    if (c.form != FpuCase::known) return;
    s.fpscr = (s.fpscr & ~(kFpscrPr | kFpscrSz)) | c.mode;
    s.r[1] = s.fpscr;
    s.r[2] = c.mode;
}

struct Vector { Op op; uint32_t fpscr; uint64_t a, b, c, result; };
constexpr Vector kVectors[] = {
#define V(op, fpscr, a, b, c, result) {Op::op, 0x##fpscr##u, 0x##a##ull, 0x##b##ull, 0x##c##ull, 0x##result##ull},
#include "fpu_vectors.inc"
#undef V
};

}  // namespace

TEST_CASE(what_moves_bits) {
    Guest g;
    Chance chance{0x2468ACE1u};
    unsigned rows = 0;
    Op last = Op::invalid;
    for (const FpuCase& c : g.cases) {
        FpuState nothing;
        if (!move_by_model(c, nothing)) continue;
        rows += c.op != last;
        last = c.op;
        for (unsigned turn = 0; turn < 32; ++turn) {
            g.random_state(chance);
            // Every mode in turn; the bits of FPSCR that keep causes and flags have to stay as they are.
            const uint32_t fpscr = (chance.next() & 0x0023FFFCu) | (turn & 1) | (turn >> 1 & 1) * kFpscrDn | (turn >> 2 & 1) * kFpscrPr | (turn >> 3 & 1) * kFpscrSz;
            g.ctx.fpscr = fpscr;
            FpuState expected = FpuState::of(g);
            enter(c, expected);
            move_by_model(c, expected);
            g.run(c.address);
            if (!same(c, FpuState::of(g), expected, fpscr)) break;
        }
    }
    CHECK_EQ(rows, 27u);                                         // 7 moves, 6 that take a register as it is, 10 of FPSCR and FPUL, the 4 of the chip's own
}

TEST_CASE(what_computes) {
    Guest g;
    Chance chance{0x13579BDFu};
    std::vector<unsigned> used(g.cases.size());
    unsigned tried = 0;
    for (const Vector& v : kVectors) {
        const bool doubles = (v.fpscr & kFpscrPr) != 0;
        for (size_t k = 0; k < g.cases.size() && complaints <= 12; ++k) {
            const FpuCase& c = g.cases[k];
            if (c.op != v.op || (c.form == FpuCase::known && c.mode != (v.fpscr & kFpscrPr))) continue;
            const bool pairs = c.op == Op::fcnvds || c.op == Op::fcnvsd;                                                // their fields are numbers of pairs
            if (doubles && !pairs && ((c.n | c.m) & 1)) continue;
            const unsigned n = pairs ? 2u * c.n : c.n, m = pairs ? 2u * c.m : c.m;
            g.random_state(chance);
            g.ctx.fpscr = v.fpscr | (chance.below(2) && c.form != FpuCase::known ? kFpscrSz : 0) | (chance.below(2) ? kFpscrFr : 0) | (chance.next() & 0x1Fu) << 2;                      // the flags too
            FpuState s = FpuState::of(g);
            enter(c, s);
            const auto put = [&](std::array<uint32_t, 16>& fr, unsigned at, uint64_t value) { if (doubles) { fr[at] = uint32_t(value >> 32); fr[at + 1] = uint32_t(value); } else fr[at] = uint32_t(value); };
            const auto get = [&](const std::array<uint32_t, 16>& fr, unsigned at) { return doubles ? uint64_t(fr[at]) << 32 | fr[at + 1] : uint64_t(fr[at]); };

            // Operands. When two of them are one register, only vectors fit that have the same number twice.
            bool fits = true;
            switch (v.op) {
                case Op::fmac: put(s.fr, n, v.c); put(s.fr, m, v.b); put(s.fr, 0, v.a); fits = get(s.fr, n) == v.c && get(s.fr, m) == v.b; break;
                case Op::fsqrt: put(s.fr, n, v.a); break;
                case Op::ftrc: case Op::fcnvds: put(s.fr, m, v.a); break;
                case Op::float_: case Op::fcnvsd: s.fpul = uint32_t(v.a); break;
                default: put(s.fr, m, v.b); put(s.fr, n, v.a); fits = get(s.fr, m) == v.b; break;
            }
            if (!fits) continue;
            std::copy(s.fr.begin(), s.fr.end(), g.ctx.fr);
            g.ctx.fpul = s.fpul;
            const uint32_t before = g.ctx.fpscr;
            switch (v.op) {
                case Op::fcmp_eq: case Op::fcmp_gt: s.t = uint32_t(v.result); break;
                case Op::ftrc: case Op::fcnvds: s.fpul = uint32_t(v.result); break;
                default: put(s.fr, n, v.result); break;
            }
            g.run(c.address);
            ++tried;
            ++used[k];
            if (!same(c, FpuState::of(g), s, before)) std::printf("      operands %llX %llX %llX\n", static_cast<unsigned long long>(v.a), static_cast<unsigned long long>(v.b), static_cast<unsigned long long>(v.c));
        }
    }
    std::printf("  %u results\n", tried);
    CHECK(tried > 30000);
    // No translation is left out: each has been given something it can compute.
    for (size_t k = 0; k < g.cases.size(); ++k) {
        const FpuCase& c = g.cases[k];
        FpuState nothing;
        const bool odd_double = c.form == FpuCase::known && c.mode == kFpscrPr && ((c.n | c.m) & 1);
        if (used[k] || odd_double || move_by_model(c, nothing)) continue;
        std::printf("    nothing for %s, fields %u and %u, %s %X\n", isa::row(c.op).name, unsigned(c.n), unsigned(c.m), form_name(c.form), unsigned(c.mode));
        CHECK(used[k] != 0);
    }
}

// The way to one rounding for a host without the instruction, on every host.
TEST_CASE(one_rounding_in_doubles) {
    unsigned wrong = 0, hard = 0;
    for (const Vector& v : kVectors) {
        if (v.op != Op::fmac) continue;
        volatile float a = ops::fpu::to_float(uint32_t(v.a)), b = ops::fpu::to_float(uint32_t(v.b)), c = ops::fpu::to_float(uint32_t(v.c));
        set_float_modes(v.fpscr);
        volatile float r = ops::fpu::multiply_add_in_double(a, b, c, (v.fpscr & kFpscrRound) == 0);
        volatile float twice = float(double(a) * double(b) + double(c));
        volatile float each = a * b;
        volatile float both = each + c;
        set_float_modes(0);
        ++nue_test::checks();
        const uint32_t got = ops::fpu::single(r);
        if (got != uint32_t(v.result) && ++wrong <= 5) std::printf("    %08X * %08X + %08X with FPSCR %X: %08X, expected %08X\n", unsigned(v.a), unsigned(v.b), unsigned(v.c), unsigned(v.fpscr), unsigned(got), unsigned(v.result));
        hard += ops::fpu::single(twice) != uint32_t(v.result) || ops::fpu::single(both) != uint32_t(v.result);
    }
    CHECK_EQ(wrong, 0u);
    CHECK(hard > 50);                                            // the vectors tell one rounding from two
}

TEST_MAIN_BEGIN
RUN(what_moves_bits);
RUN(what_computes);
RUN(one_rounding_in_doubles);
TEST_MAIN_END
