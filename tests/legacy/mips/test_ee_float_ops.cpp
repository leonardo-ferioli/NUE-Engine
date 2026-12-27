// The functions of ops/ee_float.hpp by themselves: against the same rules written another way (ee_float_reference.hpp) over some hundred thousand operands, against whole-number division and roots, against values that
// were measured on a console, one lane against four, and in every rounding mode of the host. The other way of writing them is first asked for the console's 901 recorded answers itself.
#include "nue_legacy/mips/ops/ee_float.hpp"
#include "nue_legacy/mips/ops/vu0.hpp"
#include "nue_legacy/mips/rounding.hpp"

#include "ee_float_records.hpp"
#include "ee_float_reference.hpp"
#include "nue_test.h"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;
namespace ee = nue::legacy::mips::ops::ee_float;
namespace vu0_ops = nue::legacy::mips::ops::vu0;
namespace reference = ee_float_reference;

namespace {

uint32_t events_of(const reference::Outcome& r) {
    return (r.over ? ee::kOverflow : 0u) | (r.under ? ee::kUnderflow : 0u) | (r.lost ? ee::kProductUnderflow : 0u) | (r.invalid ? ee::kInvalid : 0u) | (r.by_zero ? ee::kDivisionByZero : 0u);
}
// True when they agree; otherwise it says who asked for what
bool agree(const char* name, uint32_t a, uint32_t b, const ee::Result& got, const reference::Outcome& wanted) {
    if (got.bits == wanted.bits && got.events == events_of(wanted)) return true;
    std::printf("  %s %08x %08x: %08x, events %x, instead of %08x, events %x\n", name, unsigned(a), unsigned(b), unsigned(got.bits), unsigned(got.events), unsigned(wanted.bits), unsigned(events_of(wanted)));
    return false;
}
// Asks until something is wrong, and says how often it was right
template <class Ask> void many(unsigned times, Ask ask) {
    reference::Random random;
    unsigned right = 0;
    while (right < times && ask(random)) ++right;
    CHECK_EQ(right, times);
}

}  // namespace

TEST_CASE(the_reference_gives_what_the_console_gave) {
    unsigned looked = 0;
    for (const FloatFile& file : kFloatFiles) for (const FloatRecord& r : read_float_records(std::string(NUE_EE_FLOAT_RECORDS "/ee_float_") + file.name)) {
        const uint32_t x = r.operands[0], y = r.operands.back();
        const uint32_t acc = r.has_acc ? reference::add(r.acc, 0x80000000).bits : 0;
        const std::string& o = r.operation;
        const double vx = reference::value(x), vy = reference::value(y);
        const uint32_t got = o == "add_s" || o == "adda_s"     ? reference::add(x, y).bits
                             : o == "sub_s" || o == "suba_s"   ? reference::sub(x, y).bits
                             : o == "mul_s" || o == "mula_s"   ? reference::mul(x, y).bits
                             : o == "madd_s" || o == "madda_s" ? reference::madd(acc, false, x, y, false).bits
                             : o == "msub_s" || o == "msuba_s" ? reference::madd(acc, false, x, y, true).bits
                             : o == "div_s"                    ? reference::div(x, y).bits
                             : o == "sqrt_s"                   ? reference::root(x).bits
                             : o == "rsqrt_s"                  ? reference::rsqrt(x, y).bits
                             : o == "max_s"                    ? reference::maximum(x, y)
                             : o == "min_s"                    ? reference::minimum(x, y)
                             : o == "abs_s"                    ? x & 0x7FFFFFFF
                             : o == "neg_s"                    ? x ^ 0x80000000
                             : o == "cvt_w_s"                  ? reference::to_int(x, 0)
                             : o == "cvt_s_w"                  ? reference::from_int(x, 0)
                             : o == "c_eq_s"                   ? uint32_t(vx == vy)
                             : o == "c_lt_s"                   ? uint32_t(vx < vy)
                             : o == "c_le_s"                   ? uint32_t(vx <= vy)
                             : o == "c_f_s"                    ? 0u
                                                               : x;            // mov_s
        ++looked;
        if (got != r.result) std::printf("  %s, not %08x\n", r.text.c_str(), unsigned(got));
        CHECK(got == r.result);
    }
    CHECK_EQ(looked, 901u);
}

TEST_CASE(sums) {
    many(300000, [](reference::Random& random) {
        const uint32_t a = random.operand(), b = random.beside(a);
        return agree("add", a, b, ee::add(a, b), reference::add(a, b)) && agree("sub", a, b, ee::sub(a, b), reference::sub(a, b));
    });
}
TEST_CASE(products) {
    unsigned less = 0, not_the_same = 0;
    many(300000, [&](reference::Random& random) {
        const uint32_t a = random.operand(), b = random.beside(a);
        const ee::Result r = ee::mul(a, b);
        // Beside the exact product, cut off: the same or one less in the last place
        if (reference::power(a) && reference::power(b) && !r.events) {
            const uint64_t exact = uint64_t((a & 0x7FFFFF) + 0x800000) * ((b & 0x7FFFFF) + 0x800000);
            const uint32_t two = uint32_t(exact >> 47), cut = (uint32_t(reference::power(a) + reference::power(b) - 127) + two) << 23 | (uint32_t(exact >> (23 + two)) & 0x7FFFFF);
            const uint32_t gap = cut - (r.bits & 0x7FFFFFFF);
            if (gap > 1) { std::printf("  %08x * %08x is %u too small\n", unsigned(a), unsigned(b), unsigned(gap)); return false; }
            less += gap;
            not_the_same += ee::mul(b, a).bits != r.bits;
        }
        return agree("mul", a, b, r, reference::mul(a, b));
    });
    std::printf("  %u of 300000 one less than the exact product, %u different the other way round\n", less, not_the_same);
    CHECK(less > 100 && not_the_same > 100);                                 // the operands were such that it matters
}
// The carry that the multiplier loses, for mantissas where it is seen and where it is not
TEST_CASE(carries_that_are_lost) {
    many(100000, [](reference::Random& random) {
        const uint32_t a = random.fraction() | 0x800000, b = random.fraction() | 0x800000;
        const bool got = ee::lost_carry(a, b, uint32_t(uint64_t(a) * b)) != 0, wanted = reference::carry_is_missing(a, b);
        if (got != wanted) std::printf("  %06x * %06x\n", unsigned(a), unsigned(b));
        return got == wanted;
    });
}
TEST_CASE(products_that_add) {
    many(300000, [](reference::Random& random) {
        const uint32_t a = random.operand(), b = random.beside(a);
        const bool over = random.next() % 8 == 0;
        const uint32_t acc = over ? 0x7FFFFFFF | (random.next() & 0x80000000) : random.next() % 4 ? random.beside(reference::mul(a, b).bits) : random.operand();
        return agree("madd", a, b, ee::madd(acc, over, a, b), reference::madd(acc, over, a, b, false)) && agree("msub", a, b, ee::msub(acc, over, a, b), reference::madd(acc, over, a, b, true));
    });
}

TEST_CASE(quotients_and_roots) {
    unsigned up = 0, not_the_nearest = 0;
    many(60000, [&](reference::Random& random) {
        const uint32_t a = random.operand(), b = random.beside(a);
        if (!agree("div", a, b, ee::div(a, b), reference::div(a, b)) || !agree("sqrt", b, 0, ee::sqrt(b), reference::root(b)) || !agree("rsqrt", a, b, ee::rsqrt(a, b), reference::rsqrt(a, b))) return false;

        // By whole numbers: between 1 and 2 the result is one of the two neighbours of the exact value, and the exact value when there is one.
        const uint64_t x = random.fraction() | 0x800000, y = random.fraction() | 0x800000;
        const uint64_t scaled = x << (x < y ? 24 : 23), below = scaled / y;
        const uint32_t q = ee::div(0x3F800000 | uint32_t(x & 0x7FFFFF), 0x3F800000 | uint32_t(y & 0x7FFFFF)).bits;
        const uint64_t found = (q & 0x7FFFFF) + 0x800000 + (x >= y || q >> 23 == 126 ? 0 : 0x800000);
        const bool exact = below * y == scaled;
        if (found != below && (exact || found != below + 1)) { std::printf("  %06x / %06x: %08x\n", unsigned(x), unsigned(y), unsigned(q)); return false; }
        up += found != below;
        not_the_nearest += (found != below) != (2 * (scaled - below * y) > y);

        const uint32_t r = ee::sqrt(0x3F800000 | uint32_t(x & 0x7FFFFF)).bits;
        const uint64_t square = x << 23, side = (r & 0x7FFFFF) + 0x800000;
        const bool at_most = side * side <= square, next_is_more = (side + 1) * (side + 1) > square, one_above = (side - 1) * (side - 1) < square && side * side > square;
        if (!(at_most && next_is_more) && !one_above) { std::printf("  the root of %06x: %08x\n", unsigned(x), unsigned(r)); return false; }
        return true;
    });
    std::printf("  of 60000 quotients %u were rounded up, %u are not the nearest\n", up, not_the_nearest);
    CHECK(up > 1000 && not_the_nearest > 1000);
}

// Measured on an SCPH-90000 by its owner, "pstef", and reported in the discussion of https://github.com/PCSX2/pcsx2/pull/12001: numbers, in the order of that report.
TEST_CASE(values_that_were_measured) {
    // A sum that is too small keeps its fraction without an exponent, and says so
    const struct { uint32_t a, b; bool minus; uint32_t result; } small_sums[] = {
        {0x0080008B, 0x008000EA, true, 0x803E0000}, {0x8080002C, 0x008000EC, false, 0x00400000}, {0x80800036, 0x00829F6A, false, 0x0027CD00}, {0x80C1AA65, 0x01200000, false, 0x007CAB36},
    };
    for (const auto& s : small_sums) {
        const ee::Result r = s.minus ? ee::sub(s.a, s.b) : ee::add(s.a, s.b);
        CHECK_EQ(r.bits, s.result);
        CHECK_EQ(r.events, uint32_t(ee::kUnderflow));
    }
    CHECK_EQ(ee::sub(0x00800001, 0x00800000).bits, 0u);                       // nothing is left of this one
    const auto flags_after = [](auto operation) { uint32_t fcr31 = 0; operation(fcr31); return ee::control(fcr31, 31); };
    // The divider says nothing about results that are too large or too small
    CHECK_EQ(flags_after([](uint32_t& f) { CHECK_EQ(ee::div_s(f, 0x00800000, 0x40000000), 0u); }), 0x01000001u);
    CHECK_EQ(flags_after([](uint32_t& f) { CHECK_EQ(ee::div_s(f, 0x5AE20690, 0x00800044), 0x7FFFFFFFu); }), 0x01000001u);
    // The root of a negative number is invalid inside rsqrt too, that of -0 as well
    CHECK_EQ(flags_after([](uint32_t& f) { ee::rsqrt_s(f, 0x3F80FD6C, 0xBF83566A); }), 0x01020041u);
    CHECK_EQ(flags_after([](uint32_t& f) { CHECK_EQ(ee::rsqrt_s(f, 0xFF3CF542, 0x80000000), 0xFFFFFFFFu); }), 0x01030061u);
    // An accumulator that went over stays there
    uint32_t fcr31 = 0;
    uint8_t over = 0;
    uint32_t acc = ee::adda_s(fcr31, over, 0x7FFFFFFF, 0x7FFFFFFF);
    CHECK_EQ(ee::madd_s(fcr31, acc, over, 0x7FFFFFFF, 0xBF800000), 0x7FFFFFFFu);
    CHECK_EQ(fcr31, 0x8010u);
    // A product that is too small: too small in MAC and zero; inside a madd, only the flag that stays
    const ee::Result lost = ee::mul(0x16A08BD5, 0x03F4FE21);
    CHECK_EQ(lost.bits, 0u);
    CHECK_EQ(ee::mac(lost.bits, lost.events, 3), 0x0808u);
    fcr31 = 0;
    acc = ee::adda_s(fcr31, over, 0x00800000, 0x00800000);
    CHECK_EQ(over, 0);
    CHECK_EQ(ee::madd_s(fcr31, acc, over, 0x00800000, 0x3F000000), 0x01000000u);
    CHECK_EQ(ee::control(fcr31, 31), 0x01000009u);
    // Small operands are zero, and nobody is told; a product too small for an exponent is zero, never a small number
    const struct { uint32_t a, b; uint32_t events; } products[] = {{0x00400000, 0x71800000, 0}, {0x00000001, 0x7F000000, 0}, {0x00400000, 0x00400000, 0}, {0x00800000, 0x3F000000, ee::kUnderflow}};
    for (const auto& p : products) {
        const ee::Result r = ee::mul(p.a, p.b);
        CHECK_EQ(r.bits, 0u);
        CHECK_EQ(r.events, p.events);
    }
}
// { adda.s -MAX, 0 ; madd.s fd, MAX, 1 } is 0, { adda.s -MAX, -MAX ; madd.s fd, MAX, 1 } is -MAX: the notes of PCSX2's pcsx2/x86/iFPUd.cpp, the same thing from another side
TEST_CASE(what_the_accumulator_remembers) {
    uint32_t fcr31 = 0;
    uint8_t over = 1;
    uint32_t acc = ee::adda_s(fcr31, over, 0xFFFFFFFF, 0);
    CHECK_EQ(over, 0);
    CHECK_EQ(ee::madd_s(fcr31, acc, over, 0x7FFFFFFF, 0x3F800000), 0u);
    acc = ee::adda_s(fcr31, over, 0xFFFFFFFF, 0xFFFFFFFF);
    CHECK_EQ(over, 1);
    CHECK_EQ(ee::madd_s(fcr31, acc, over, 0x7FFFFFFF, 0x3F800000), 0xFFFFFFFFu);
    acc = ee::madda_s(fcr31, acc, over, 0x3F800000, 0x3F800000);              // still over after a madda; a new number ends it
    CHECK_EQ(over, 1);
    CHECK_EQ(acc, 0xFFFFFFFFu);
    acc = ee::mula_s(fcr31, over, 0x3F800000, 0x3F800000);
    CHECK_EQ(over, 0);
    CHECK_EQ(ee::msub_s(fcr31, acc, over, 0x3F800000, 0x3F800000), 0u);
}

TEST_CASE(order_and_conversions) {
    many(200000, [](reference::Random& random) {
        const uint32_t a = random.operand(), b = random.beside(a), whole = random.next() >> random.next() % 32;
        const double x = reference::value(a), y = reference::value(b);
        const bool right = ee::equal(a, b) == (x == y) && ee::less(a, b) == (x < y) && ee::less_or_equal(a, b) == (x <= y) && ee::maximum(a, b) == reference::maximum(a, b) && ee::minimum(a, b) == reference::minimum(a, b)
                           && ee::to_int<0>(a) == reference::to_int(a, 0) && ee::to_int<4>(a) == reference::to_int(a, 4) && ee::to_int<12>(a) == reference::to_int(a, 12) && ee::to_int<15>(a) == reference::to_int(a, 15)
                           && ee::from_int<0>(whole) == reference::from_int(whole, 0) && ee::from_int<4>(whole) == reference::from_int(whole, 4) && ee::from_int<12>(0u - whole) == reference::from_int(0u - whole, 12)
                           && ee::from_int<15>(a) == reference::from_int(a, 15);
        if (!right) std::printf("  %08x %08x %08x\n", unsigned(a), unsigned(b), unsigned(whole));
        return right;
    });
}

// Four at once are four times one, flags included
TEST_CASE(lanes) {
    many(30000, [](reference::Random& random) {
        uint32_t a[4], b[4], acc[4];
        for (unsigned n = 0; n < 4; ++n) { a[n] = random.operand(); b[n] = random.beside(a[n]); acc[n] = random.beside(b[n]); }
        const uint32_t over = random.next() & 15;
        const ee::Results<4> sum = ee::add_lanes<4>(a, b), difference = ee::sub_lanes<4>(a, b), product = ee::mul_lanes<4>(a, b), added = ee::madd_lanes<4>(acc, over, a, b), taken = ee::madd_lanes<4>(acc, over, a, b, ee::kSign);
        for (unsigned n = 0; n < 4; ++n) {
            const bool held = over >> (3 - n) & 1;
            const ee::Result one[5] = {ee::add(a[n], b[n]), ee::sub(a[n], b[n]), ee::mul(a[n], b[n]), ee::madd(acc[n], held, a[n], b[n]), ee::msub(acc[n], held, a[n], b[n])};
            const ee::Results<4>* const four[5] = {&sum, &difference, &product, &added, &taken};
            for (unsigned k = 0; k < 5; ++k) if (four[k]->bits[n] != one[k].bits || four[k]->events[n] != one[k].events) return false;
        }
        return true;
    });
}

// A hash of what every operation gives. The host's rounding mode, and whether it takes small numbers for zero, are nothing to them.
static uint64_t everything() {
    reference::Random random;
    uint64_t hash = 0xCBF29CE484222325ull;
    const auto see = [&](const ee::Result& r) { hash = (hash ^ r.bits) * 0x100000001B3ull; hash = (hash ^ r.events) * 0x100000001B3ull; };
    for (unsigned k = 0; k < 4000; ++k) {
        const uint32_t a = random.next(), b = k % 2 ? random.next() : a ^ (random.next() & 0x81FFFFFF), acc = random.next();
        see(ee::add(a, b));
        see(ee::sub(a, b));
        see(ee::mul(a, b));
        see(ee::madd(acc, false, a, b));
        see(ee::msub(acc, false, a, b));
        see(ee::div(a, b));
        see(ee::rsqrt(a, b));
        see({ee::to_int<4>(a), ee::from_int<0>(b)});
    }
    return hash;
}
TEST_CASE(any_mode_of_the_host) {
    const uint64_t usual = everything();
    for (uint32_t mode = 1; mode < 4; ++mode) {
        set_float_modes(mode);
        const uint64_t now = everything();
        set_float_modes(0);
        CHECK(now == usual);
    }
#if defined(__x86_64__) || defined(_M_X64)
    const unsigned before = _mm_getcsr();
    _mm_setcsr(before | 0x8040);                                              // small results and small operands are zero
    const uint64_t now = everything();
    _mm_setcsr(before);
    CHECK(now == usual);
#endif
}

// What the lanes that are not written do to the flags, and the flags that stay
TEST_CASE(flag_registers) {
    R5900Context ctx;
    ctx.vu_status = 0x830;
    const Vec4 one = vu0_ops::all(0x3F800000), minus_one = vu0_ops::all(0xBF800000);
    const vu0_ops::Sums zero = vu0_ops::add<10, true>(ctx, one, minus_one);
    CHECK_EQ(zero.v.u32[0], 0u);
    CHECK_EQ(ctx.vu_mac, 0x000Au);
    CHECK_EQ(ctx.vu_status, 0x871u);                                          // the divider's two bits stay, with the flags that stay
    vu0_ops::mul<1, false>(ctx, one, minus_one);
    CHECK_EQ(ctx.vu_mac, 0x000Au);                                            // nobody was going to read it
    CHECK_EQ(ctx.vu_status, 0x8F1u);
    vu0_ops::put_acc<9>(ctx, vu0_ops::mul<9, true>(ctx, vu0_ops::all(0x7FFFFFFF), vu0_ops::all(0xC0000000)));
    CHECK_EQ(ctx.vu_mac, 0x9090u);
    CHECK_EQ(ctx.vu_status, 0xAFAu);
    CHECK_EQ(ctx.vacc_over, 9);
    CHECK_EQ(ctx.vacc.u32[0], 0xFFFFFFFFu);
    CHECK_EQ(ctx.vacc.u32[1], 0u);
    vu0_ops::put_acc<8>(ctx, vu0_ops::madd<8, true>(ctx, one, one));          // x: still over
    CHECK_EQ(ctx.vacc_over, 9);
    vu0_ops::put_acc<8>(ctx, vu0_ops::mul<8, true>(ctx, one, one));
    CHECK_EQ(ctx.vacc_over, 1);
}

TEST_MAIN_BEGIN
RUN(the_reference_gives_what_the_console_gave);
RUN(sums);
RUN(products);
RUN(carries_that_are_lost);
RUN(products_that_add);
RUN(quotients_and_roots);
RUN(values_that_were_measured);
RUN(what_the_accumulator_remembers);
RUN(order_and_conversions);
RUN(lanes);
RUN(any_mode_of_the_host);
RUN(flag_registers);
TEST_MAIN_END
