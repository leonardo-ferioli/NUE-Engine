// The functions of ops/mmi.hpp and ops/r5900.hpp by themselves, against their definitions written another way: one lane at a time, in 64-bit arithmetic that cannot wrap, over random operands whose lanes are often
// at the ends of their range. test_ee_int has the console's own answers; this one asks every lane for every kind of number, and the shuffles for registers whose sixteen bytes all differ.
#include "nue_legacy/mips/ops/mmi.hpp"
#include "nue_legacy/mips/ops/r5900.hpp"

#include "nue_test.h"

#include <cinttypes>
#include <cstdio>

using namespace nue::legacy::mips;
namespace mmi = nue::legacy::mips::ops::mmi;
namespace r5900 = nue::legacy::mips::ops::r5900;

namespace {
constexpr unsigned kRounds = 3000;

struct Random {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    uint64_t next() {                                            // xorshift64
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return state;
    }
};

// Lane i of `bits` bits, as a number with a sign or without one
uint64_t lane(const Reg128& r, unsigned bits, unsigned i) {
    const uint64_t half = r.u64[i * bits / 64] >> (i * bits % 64);
    return bits == 64 ? half : half & ((uint64_t(1) << bits) - 1);
}
int64_t signed_lane(const Reg128& r, unsigned bits, unsigned i) {
    const uint64_t v = lane(r, bits, i), sign = uint64_t(1) << (bits - 1);
    return int64_t((v ^ sign) - sign);
}
void put(Reg128& r, unsigned bits, unsigned i, uint64_t v) {
    const uint64_t mask = (bits == 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1) << (i * bits % 64);
    uint64_t& half = r.u64[i * bits / 64];
    half = (half & ~mask) | (v << (i * bits % 64) & mask);
}
int64_t clamp(int64_t v, int64_t low, int64_t high) { return v < low ? low : v > high ? high : v; }

// Random bits, or a register of lanes that are 0, 1, -1, the greatest, the smallest number, or random
Reg128 operand(Random& random) {
    Reg128 r = {{random.next(), random.next()}};
    const unsigned bits = 8u << (random.next() >> 20 & 3);
    if (bits == 64) return r;
    for (unsigned i = 0; i < 128 / bits; ++i) {
        const uint64_t top = uint64_t(1) << (bits - 1);
        switch (random.next() >> 20 & 7) {
        case 0: put(r, bits, i, 0); break;
        case 1: put(r, bits, i, 1); break;
        case 2: put(r, bits, i, ~uint64_t(0)); break;
        case 3: put(r, bits, i, top); break;
        case 4: put(r, bits, i, top - 1); break;
        default: break;
        }
    }
    return r;
}

bool same(const Reg128& a, const Reg128& b) { return a.u64[0] == b.u64[0] && a.u64[1] == b.u64[1]; }
void show(const char* what, const Reg128& r) { std::printf("    %-7s %016" PRIx64 " %016" PRIx64 "\n", what, r.u64[1], r.u64[0]); }

// One operation over many operands. It stops at the first pair that is wrong, and shows it.
template <class Operation, class Definition> void compare(const char* name, Operation operation, Definition definition) {
    Random random;
    for (unsigned k = 0; k < kRounds; ++k) {
        const Reg128 a = operand(random), b = k % 16 ? operand(random) : a;
        const Reg128 got = operation(a, b), wanted = definition(a, b);
        if (same(got, wanted)) continue;
        std::printf("  %s\n", name);
        show("a", a);
        show("b", b);
        show("got", got);
        show("wanted", wanted);
        CHECK(!"an operation differs from its definition");
        return;
    }
    CHECK(true);
}
// f(x, y) for each lane, as numbers with a sign or without one; the result is cut to the lane
template <class Operation, class F> void lanes(const char* name, Operation operation, unsigned bits, bool with_sign, F f) {
    compare(name, operation, [&](const Reg128& a, const Reg128& b) {
        Reg128 r = {};
        for (unsigned i = 0; i < 128 / bits; ++i) {
            const int64_t x = with_sign ? signed_lane(a, bits, i) : int64_t(lane(a, bits, i)), y = with_sign ? signed_lane(b, bits, i) : int64_t(lane(b, bits, i));
            put(r, bits, i, uint64_t(f(x, y)));
        }
        return r;
    });
}
#define NUE_LANES(name, bits, with_sign, expression) lanes(#name, mmi::name, bits, with_sign, [](int64_t x, int64_t y) -> int64_t { return expression; })
}  // namespace

TEST_CASE(arithmetic) {
    NUE_LANES(paddb, 8, false, x + y);
    NUE_LANES(paddh, 16, false, x + y);
    NUE_LANES(paddw, 32, false, x + y);
    NUE_LANES(psubb, 8, false, x - y);
    NUE_LANES(psubh, 16, false, x - y);
    NUE_LANES(psubw, 32, false, x - y);
    NUE_LANES(paddsb, 8, true, clamp(x + y, -0x80, 0x7F));
    NUE_LANES(paddsh, 16, true, clamp(x + y, -0x8000, 0x7FFF));
    NUE_LANES(paddsw, 32, true, clamp(x + y, -0x80000000ll, 0x7FFFFFFF));
    NUE_LANES(psubsb, 8, true, clamp(x - y, -0x80, 0x7F));
    NUE_LANES(psubsh, 16, true, clamp(x - y, -0x8000, 0x7FFF));
    NUE_LANES(psubsw, 32, true, clamp(x - y, -0x80000000ll, 0x7FFFFFFF));
    NUE_LANES(paddub, 8, false, clamp(x + y, 0, 0xFF));
    NUE_LANES(padduh, 16, false, clamp(x + y, 0, 0xFFFF));
    NUE_LANES(padduw, 32, false, clamp(x + y, 0, 0xFFFFFFFFll));
    NUE_LANES(psubub, 8, false, clamp(x - y, 0, 0xFF));
    NUE_LANES(psubuh, 16, false, clamp(x - y, 0, 0xFFFF));
    NUE_LANES(psubuw, 32, false, clamp(x - y, 0, 0xFFFFFFFFll));
    compare("padsbh", mmi::padsbh, [](const Reg128& a, const Reg128& b) {
        Reg128 r = {};
        for (unsigned i = 0; i < 8; ++i) put(r, 16, i, i < 4 ? lane(a, 16, i) - lane(b, 16, i) : lane(a, 16, i) + lane(b, 16, i));
        return r;
    });
}

TEST_CASE(comparisons) {
    NUE_LANES(pcgtb, 8, true, x > y ? -1 : 0);
    NUE_LANES(pcgth, 16, true, x > y ? -1 : 0);
    NUE_LANES(pcgtw, 32, true, x > y ? -1 : 0);
    NUE_LANES(pceqb, 8, true, x == y ? -1 : 0);
    NUE_LANES(pceqh, 16, true, x == y ? -1 : 0);
    NUE_LANES(pceqw, 32, true, x == y ? -1 : 0);
    NUE_LANES(pmaxh, 16, true, x > y ? x : y);
    NUE_LANES(pmaxw, 32, true, x > y ? x : y);
    NUE_LANES(pminh, 16, true, x < y ? x : y);
    NUE_LANES(pminw, 32, true, x < y ? x : y);
    lanes("pabsh", [](const Reg128&, const Reg128& b) { return mmi::pabsh(b); }, 16, true, [](int64_t, int64_t y) { return clamp(y < 0 ? -y : y, 0, 0x7FFF); });
    lanes("pabsw", [](const Reg128&, const Reg128& b) { return mmi::pabsw(b); }, 32, true, [](int64_t, int64_t y) { return clamp(y < 0 ? -y : y, 0, 0x7FFFFFFF); });
}

TEST_CASE(logic) {
    NUE_LANES(pand, 8, false, x & y);
    NUE_LANES(por, 8, false, x | y);
    NUE_LANES(pxor, 8, false, x ^ y);
    NUE_LANES(pnor, 8, false, ~(x | y));
}

TEST_CASE(shifts) {
    // By a register: words 0 and 2, five bits of the amount, the result sign extended over 64 bits
    const auto variable = [](const char* name, auto operation, auto shift) {
        compare(name, operation, [&](const Reg128& a, const Reg128& b) {
            Reg128 r = {};
            for (unsigned i = 0; i < 2; ++i) {
                Reg128 word = {};
                put(word, 32, 0, shift(a, 2 * i, unsigned(lane(b, 32, 2 * i) & 31)));
                put(r, 64, i, uint64_t(signed_lane(word, 32, 0)));
            }
            return r;
        });
    };
    variable("psllvw", mmi::psllvw, [](const Reg128& a, unsigned i, unsigned n) { return lane(a, 32, i) << n; });
    variable("psrlvw", mmi::psrlvw, [](const Reg128& a, unsigned i, unsigned n) { return lane(a, 32, i) >> n; });
    variable("psravw", mmi::psravw, [](const Reg128& a, unsigned i, unsigned n) { return uint64_t(signed_lane(a, 32, i) >> n); });
    for (unsigned sa = 0; sa < 16; ++sa) {
        compare("qfsrv", [sa](const Reg128& a, const Reg128& b) { return mmi::qfsrv(a, b, sa); }, [sa](const Reg128& a, const Reg128& b) {
            Reg128 r = {};
            for (unsigned i = 0; i < 16; ++i) put(r, 8, i, i + sa < 16 ? lane(b, 8, i + sa) : lane(a, 8, i + sa - 16));
            return r;
        });
    }
}

// Bytes 0x10 to 0x1F in rs, 0x00 to 0x0F in rt, the lowest first: the result says where each came from. Highest byte first, as the console's manual draws a register.
TEST_CASE(places) {
    Reg128 a = {}, b = {};
    for (unsigned i = 0; i < 16; ++i) { put(a, 8, i, 0x10 + i); put(b, 8, i, i); }
    const auto check = [](const char* name, const Reg128& r, const char* wanted) {
        char got[40];
        std::snprintf(got, sizeof got, "%016" PRIx64 "%016" PRIx64, r.u64[1], r.u64[0]);
        if (std::strcmp(got, wanted)) std::printf("  %s\n", name);
        CHECK_STR(got, wanted);
    };
    const struct { const char* name; Reg128 (*operation)(const Reg128&, const Reg128&); const char* wanted; } two[] = {
        {"pextlb", mmi::pextlb, "17071606150514041303120211011000"},
        {"pextlh", mmi::pextlh, "17160706151405041312030211100100"},
        {"pextlw", mmi::pextlw, "17161514070605041312111003020100"},
        {"pextub", mmi::pextub, "1f0f1e0e1d0d1c0c1b0b1a0a19091808"},
        {"pextuh", mmi::pextuh, "1f1e0f0e1d1c0d0c1b1a0b0a19180908"},
        {"pextuw", mmi::pextuw, "1f1e1d1c0f0e0d0c1b1a19180b0a0908"},
        {"ppacb", mmi::ppacb, "1e1c1a18161412100e0c0a0806040200"},
        {"ppach", mmi::ppach, "1d1c1918151411100d0c090805040100"},
        {"ppacw", mmi::ppacw, "1b1a1918131211100b0a090803020100"},
        {"pcpyld", mmi::pcpyld, "17161514131211100706050403020100"},
        {"pcpyud", mmi::pcpyud, "0f0e0d0c0b0a09081f1e1d1c1b1a1918"},
        {"pinth", mmi::pinth, "1f1e07061d1c05041b1a030219180100"},
        {"pinteh", mmi::pinteh, "1d1c0d0c191809081514050411100100"},
    };
    for (const auto& t : two) check(t.name, t.operation(a, b), t.wanted);
    const struct { const char* name; Reg128 (*operation)(const Reg128&); const char* wanted; } one[] = {
        {"pcpyh", mmi::pcpyh, "09080908090809080100010001000100"},
        {"pexeh", mmi::pexeh, "0f0e09080b0a0d0c0706010003020504"},
        {"pexch", mmi::pexch, "0f0e0b0a0d0c09080706030205040100"},
        {"prevh", mmi::prevh, "09080b0a0d0c0f0e0100030205040706"},
        {"pexew", mmi::pexew, "0f0e0d0c03020100070605040b0a0908"},
        {"pexcw", mmi::pexcw, "0f0e0d0c070605040b0a090803020100"},
        {"prot3w", mmi::prot3w, "0f0e0d0c030201000b0a090807060504"},
    };
    for (const auto& t : one) check(t.name, t.operation(b), t.wanted);
    // HI = a, LO = b
    check("pmfhl.lw", mmi::pmfhl_lw(a, b), "1b1a19180b0a09081312111003020100");
    check("pmfhl.uw", mmi::pmfhl_uw(a, b), "1f1e1d1c0f0e0d0c1716151407060504");
    check("pmfhl.lh", mmi::pmfhl_lh(a, b), "1d1c19180d0c09081514111005040100");
    // to HI = a, LO = b, from a register whose bytes are 0x20 to 0x2F
    Reg128 c = {}, hi = a, lo = b;
    for (unsigned i = 0; i < 16; ++i) put(c, 8, i, 0x20 + i);
    mmi::pmthl_lw(hi, lo, c);
    check("pmthl.lw, HI", hi, "1f1e1d1c2f2e2d2c1716151427262524");
    check("pmthl.lw, LO", lo, "0f0e0d0c2b2a29280706050423222120");
}

TEST_CASE(colours) {
    // pext5: bits 0-4, 5-9, 10-14 and 15 of each word become the upper bits of its four bytes. ppac5 takes them from there; together they give back the sixteen bits
    const unsigned width[4] = {5, 5, 5, 1};
    compare("pext5", [](const Reg128& a, const Reg128&) { return mmi::pext5(a); }, [&](const Reg128& a, const Reg128&) {
        Reg128 r = {};
        for (unsigned i = 0; i < 4; ++i) for (unsigned part = 0, at = 0; part < 4; at += width[part++]) put(r, 8, 4 * i + part, (lane(a, 32, i) >> at & ((1u << width[part]) - 1)) << (8 - width[part]));
        return r;
    });
    compare("ppac5", [](const Reg128& a, const Reg128&) { return mmi::ppac5(a); }, [&](const Reg128& a, const Reg128&) {
        Reg128 r = {};
        for (unsigned i = 0; i < 4; ++i) {
            uint64_t v = 0;
            for (unsigned part = 0, at = 0; part < 4; at += width[part++]) v |= lane(a, 8, 4 * i + part) >> (8 - width[part]) << at;
            put(r, 32, i, v);
        }
        return r;
    });
    compare("ppac5 of pext5", [](const Reg128& a, const Reg128&) { return mmi::ppac5(mmi::pext5(a)); }, [](const Reg128& a, const Reg128&) {
        Reg128 r = {};
        for (unsigned i = 0; i < 4; ++i) put(r, 32, i, lane(a, 16, 2 * i));
        return r;
    });
}

// ---- operations on HI and LO: three registers to compare for each pair of operands
namespace {
struct Three { Reg128 d = {}, hi = {}, lo = {}; };
template <class Operation, class Definition> void compare_pair(const char* name, Operation operation, Definition definition) {
    Random random;
    for (unsigned k = 0; k < kRounds; ++k) {
        const Reg128 a = operand(random), b = operand(random), hi = operand(random), lo = operand(random);
        Three got{{}, hi, lo}, wanted{{}, hi, lo};
        operation(got, a, b);
        definition(wanted, a, b);
        if (same(got.d, wanted.d) && same(got.hi, wanted.hi) && same(got.lo, wanted.lo)) continue;
        std::printf("  %s\n", name);
        show("a", a); show("b", b); show("hi", hi); show("lo", lo);
        show("got", got.d); show("  hi", got.hi); show("  lo", got.lo);
        show("wanted", wanted.d); show("  hi", wanted.hi); show("  lo", wanted.lo);
        CHECK(!"an operation differs from its definition");
        return;
    }
    CHECK(true);
}
uint64_t extended(uint64_t v) { return uint64_t(int64_t(((v & 0xFFFFFFFFu) ^ 0x80000000u)) - int64_t(0x80000000ll)); }

// before (0: nothing), plus or minus the product of the words that begin at `half`
uint64_t multiplied(const Three& t, unsigned half, uint64_t x, uint64_t y, int sign, bool accumulate) {
    const uint64_t before = accumulate ? lane(t.hi, 32, 2 * half) << 32 | lane(t.lo, 32, 2 * half) : 0;
    return sign < 0 ? before - x * y : before + x * y;
}
void to_pair(Three& t, unsigned half, uint64_t v) {
    put(t.lo, 64, half, extended(v));
    put(t.hi, 64, half, extended(v >> 32));
}
}  // namespace

TEST_CASE(words_multiplied) {
    const struct { const char* name; Reg128 (*operation)(Reg128&, Reg128&, const Reg128&, const Reg128&); bool with_sign, accumulate; int sign; } list[] = {
        {"pmultw", mmi::pmultw, true, false, 1}, {"pmultuw", mmi::pmultuw, false, false, 1}, {"pmaddw", mmi::pmaddw, true, true, 1}, {"pmadduw", mmi::pmadduw, false, true, 1}, {"pmsubw", mmi::pmsubw, true, true, -1},
    };
    for (const auto& o : list) {
        compare_pair(o.name, [&](Three& t, const Reg128& a, const Reg128& b) { t.d = o.operation(t.hi, t.lo, a, b); }, [&](Three& t, const Reg128& a, const Reg128& b) {
            for (unsigned i = 0; i < 2; ++i) {
                const uint64_t x = o.with_sign ? uint64_t(signed_lane(a, 32, 2 * i)) : lane(a, 32, 2 * i), y = o.with_sign ? uint64_t(signed_lane(b, 32, 2 * i)) : lane(b, 32, 2 * i);
                const uint64_t v = multiplied(t, i, x, y, o.sign, o.accumulate);
                to_pair(t, i, v);
                put(t.d, 64, i, v);
            }
        });
    }
}

// Word k of the eight that the halfwords make: 0, 1 in LO, 2, 3 in HI, 4, 5 in the upper half of LO, 6, 7 in that of HI
static void put_word(Three& t, unsigned k, uint64_t v) {
    put(k & 2 ? t.hi : t.lo, 32, (k & 1) + (k & 4) / 2, v);
    if (!(k & 1)) put(t.d, 32, k / 2, v);
}
static uint64_t get_word(const Three& t, unsigned k) { return lane(k & 2 ? t.hi : t.lo, 32, (k & 1) + (k & 4) / 2); }

TEST_CASE(halfwords_multiplied) {
    const auto product = [](const Reg128& a, const Reg128& b, unsigned k) { return uint64_t(signed_lane(a, 16, k) * signed_lane(b, 16, k)); };
    const auto check = [&](const char* name, Reg128 (*operation)(Reg128&, Reg128&, const Reg128&, const Reg128&), auto word) {
        compare_pair(name, [&](Three& t, const Reg128& a, const Reg128& b) { t.d = operation(t.hi, t.lo, a, b); },
                     [&](Three& t, const Reg128& a, const Reg128& b) { for (unsigned k = 0; k < 8; ++k) put_word(t, k, word(t, a, b, k)); });
    };
    check("pmulth", mmi::pmulth, [&](const Three&, const Reg128& a, const Reg128& b, unsigned k) { return product(a, b, k); });
    check("pmaddh", mmi::pmaddh, [&](const Three& t, const Reg128& a, const Reg128& b, unsigned k) { return get_word(t, k) + product(a, b, k); });
    check("pmsubh", mmi::pmsubh, [&](const Three& t, const Reg128& a, const Reg128& b, unsigned k) { return get_word(t, k) - product(a, b, k); });
    check("phmadh", mmi::phmadh, [&](const Three&, const Reg128& a, const Reg128& b, unsigned k) { return k & 1 ? product(a, b, k) : product(a, b, k + 1) + product(a, b, k); });
    check("phmsbh", mmi::phmsbh, [&](const Three&, const Reg128& a, const Reg128& b, unsigned k) { return k & 1 ? ~product(a, b, k) : product(a, b, k + 1) - product(a, b, k); });
}

// quotient * divisor + remainder = dividend, and the remainder is smaller than the divisor and has the sign of the dividend; a zero divisor has the results that are on record
static bool divides(int64_t dividend, int64_t divisor, uint64_t quotient, uint64_t remainder, bool with_sign) {
    if (divisor == 0) return quotient == extended(with_sign && dividend < 0 ? 1 : ~uint64_t(0)) && remainder == extended(uint64_t(dividend));
    int64_t q = int64_t(extended(quotient)), r = int64_t(extended(remainder));
    if (uint64_t(q) != quotient || uint64_t(r) != remainder) return false;                    // each is sign extended, the unsigned ones too
    if (!with_sign) { q &= 0xFFFFFFFF; r &= 0xFFFFFFFF; }
    if (with_sign && dividend == -0x80000000ll && divisor == -1) return q == dividend && r == 0;
    const int64_t size = divisor < 0 ? -divisor : divisor;
    return q * divisor + r == dividend && (r < 0 ? -r : r) < size && (r == 0 || (r < 0) == (dividend < 0));
}

TEST_CASE(division) {
    Random random;
    unsigned wrong = 0;
    for (unsigned k = 0; k < kRounds; ++k) {
        const Reg128 a = operand(random);
        Reg128 b = operand(random), hi = operand(random), lo = operand(random);
        if (k & 1) for (unsigned i = 0; i < 4; ++i) b.u32[i] >>= random.next() >> 40 & 31;                  // small divisors have more to say
        const Reg128 hi_before = hi, lo_before = lo;
        mmi::pdivw(hi, lo, a, b);
        for (unsigned i = 0; i < 2; ++i) wrong += !divides(signed_lane(a, 32, 2 * i), signed_lane(b, 32, 2 * i), lane(lo, 64, i), lane(hi, 64, i), true);
        mmi::pdivuw(hi, lo, a, b);
        for (unsigned i = 0; i < 2; ++i) wrong += !divides(int64_t(lane(a, 32, 2 * i)), int64_t(lane(b, 32, 2 * i)), lane(lo, 64, i), lane(hi, 64, i), false);
        mmi::pdivbw(hi, lo, a, b);
        for (unsigned i = 0; i < 4; ++i) wrong += !divides(signed_lane(a, 32, i), signed_lane(b, 16, 0), extended(lane(lo, 32, i)), extended(lane(hi, 32, i)), true);
        // The second divider: the upper halves, and the lower ones as they were
        hi = hi_before;
        lo = lo_before;
        r5900::div<1>(hi, lo, a.u32[0], b.u32[0]);
        wrong += !divides(signed_lane(a, 32, 0), signed_lane(b, 32, 0), lo.u64[1], hi.u64[1], true) || hi.u64[0] != hi_before.u64[0] || lo.u64[0] != lo_before.u64[0];
        r5900::divu<1>(hi, lo, a.u32[0], b.u32[0]);
        wrong += !divides(int64_t(lane(a, 32, 0)), int64_t(lane(b, 32, 0)), lo.u64[1], hi.u64[1], false) || hi.u64[0] != hi_before.u64[0] || lo.u64[0] != lo_before.u64[0];
    }
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(from_hi_and_lo) {
    // The low words together are one number: pmfhl.slw keeps it inside 32 bits. pmfhl.sh does that to each word, for 16
    compare("pmfhl.slw", [](const Reg128& hi, const Reg128& lo) { return mmi::pmfhl_slw(hi, lo); }, [](const Reg128& hi, const Reg128& lo) {
        Reg128 r = {};
        for (unsigned i = 0; i < 2; ++i) put(r, 64, i, uint64_t(clamp(int64_t(lane(hi, 32, 2 * i) << 32 | lane(lo, 32, 2 * i)), -0x80000000ll, 0x7FFFFFFF)));
        return r;
    });
    compare("pmfhl.sh", [](const Reg128& hi, const Reg128& lo) { return mmi::pmfhl_sh(hi, lo); }, [](const Reg128& hi, const Reg128& lo) {
        Reg128 r = {};
        for (unsigned i = 0; i < 4; ++i) {
            put(r, 16, i & 2 ? 2 + i : i, uint64_t(clamp(signed_lane(lo, 32, i), -0x8000, 0x7FFF)));
            put(r, 16, i & 2 ? 4 + i : 2 + i, uint64_t(clamp(signed_lane(hi, 32, i), -0x8000, 0x7FFF)));
        }
        return r;
    });
}

// The scalar multiplications: one pair, the other as it was, and the low word
template <unsigned Pair> static void check_scalar() {
    const struct { const char* name; uint32_t (*operation)(Reg128&, Reg128&, uint32_t, uint32_t); bool with_sign, accumulate; } list[] = {
        {"mult", r5900::mult<Pair>, true, false}, {"multu", r5900::multu<Pair>, false, false}, {"madd", r5900::madd<Pair>, true, true}, {"maddu", r5900::maddu<Pair>, false, true},
    };
    for (const auto& o : list) {
        compare_pair(o.name, [&](Three& t, const Reg128& a, const Reg128& b) { t.d.u64[0] = o.operation(t.hi, t.lo, a.u32[0], b.u32[0]); }, [&](Three& t, const Reg128& a, const Reg128& b) {
            const uint64_t x = o.with_sign ? uint64_t(signed_lane(a, 32, 0)) : lane(a, 32, 0), y = o.with_sign ? uint64_t(signed_lane(b, 32, 0)) : lane(b, 32, 0);
            const uint64_t v = multiplied(t, Pair, x, y, 1, o.accumulate);
            to_pair(t, Pair, v);
            t.d.u64[0] = v & 0xFFFFFFFFu;
        });
    }
}
TEST_CASE(scalars) {
    check_scalar<0>();
    check_scalar<1>();
    Random random;
    unsigned wrong = 0;
    for (unsigned k = 0; k < kRounds; ++k) {
        const uint32_t v = uint32_t(random.next()) >> (k & 31) ^ (k & 32 ? 0xFFFFFFFFu : 0u);
        uint32_t n = 0;
        while (n < 31 && (v >> (30 - n) & 1) == v >> 31) ++n;
        wrong += r5900::leading_sign_bits(v) != n || r5900::plzcw(uint64_t(v) << 32 | 1) != (uint64_t(n) << 32 | 30);
    }
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(r5900::leading_sign_bits(0), 31u);
    CHECK_EQ(r5900::leading_sign_bits(0xFFFFFFFFu), 31u);
    CHECK_EQ(r5900::leading_sign_bits(0x80000000u), 0u);
}

TEST_MAIN_BEGIN
RUN(arithmetic);
RUN(comparisons);
RUN(logic);
RUN(shifts);
RUN(places);
RUN(colours);
RUN(words_multiplied);
RUN(halfwords_multiplied);
RUN(division);
RUN(from_hi_and_lo);
RUN(scalars);
TEST_MAIN_END
