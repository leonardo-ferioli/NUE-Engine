// The helpers of x64_x87.h without a recompiler, on every host: ARM64 has no processor to ask. The rows are exact arithmetic, and an x86 processor (Zen) gave the same answer to each
// before it was written here. Then what a C library does with `long double`: reading digits, printing them, reducing by a period.
#include "nue_test.h"
#include "nue_legacy/x64/x64_context.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>

static constexpr uint16_t kNearest = 0x037F, kDown = 0x077F, kCut = 0x0F7F;

static X64Context fresh(std::initializer_list<X64F80> values = {}, uint16_t control = kNearest) {       // the first of them is st(0)
    X64Context c{};
    std::memset(c.st, 0, sizeof c.st);                 // fninit does not touch what is in the registers
    x64_fninit(c);
    c.fcw = control;
    for (size_t i = values.size(); i-- > 0;) x64_fld(c, values.begin()[i]);
    return c;
}
static bool same(const X64F80& a, const X64F80& b) { return a.m == b.m && a.se == b.se; }
static void show(const char* name, const X64F80& v, uint32_t status) { std::printf("  %s: %04x:%016llx, status %04x\n", name, v.se, (unsigned long long)v.m, status); }
#define CHECK_VALUE(got, expected) do { const X64F80 g_ = (got), e_ = (expected); if (!same(g_, e_)) { show("got", g_, 0); show("not", e_, 0); } CHECK(same(g_, e_)); } while (0)
static X64F80 number(int64_t v) { return x64_f80_from_int(v); }
static X64F80 of(double v) { return x64_f80_from_double(v); }
static uint64_t bits_of(double v) { uint64_t r; std::memcpy(&r, &v, 8); return r; }

// ---------------------------------------------------------------------------------------------------- arithmetic
struct Calculation { uint32_t operation; X64F80 a, b; uint16_t control; X64F80 result; uint16_t status; };
static const Calculation kCalculations[] = {
    {X64_FADD, {0xCCCCCCCCCCCCCCCDull, 0x3FFB, 0}, {0xCCCCCCCCCCCCCCCDull, 0x3FFC, 0}, 0x037F, {0x999999999999999Aull, 0x3FFD, 0}, 0x220},      // 0.1 + 0.2 is the number nearest to 0.3
    {X64_FADD, {0x8000000000000000ull, 0x3FFF, 0}, {0x8000000000000000ull, 0x3FBF, 0}, 0x037F, {0x8000000000000000ull, 0x3FFF, 0}, 0x020},      // half a unit: a tie goes to the even one
    {X64_FADD, {0x8000000000000000ull, 0x3FFF, 0}, {0xC000000000000000ull, 0x3FBF, 0}, 0x037F, {0x8000000000000001ull, 0x3FFF, 0}, 0x220},      // three quarters of a unit
    {X64_FADD, {0x8000000000000000ull, 0x3FFF, 0}, {0x8000000000000000ull, 0x3FBF, 0}, 0x0B7F, {0x8000000000000001ull, 0x3FFF, 0}, 0x220},      // and upwards
    {X64_FADD, {0xC90FDAA22168C235ull, 0x4000, 0}, {0xADF85458A2BB4A9Bull, 0x4000, 0}, 0x037F, {0xBB84177D62120668ull, 0x4001, 0}, 0x000},      // pi + e
    {X64_FSUB, {0xC90FDAA22168C235ull, 0x4000, 0}, {0xADF85458A2BB4A9Bull, 0x4000, 0}, 0x037F, {0xD8BC324BF56BBCD0ull, 0x3FFD, 0}, 0x000},      // pi - e: exact
    {X64_FSUB, {0xC000000000000000ull, 0x4000, 0}, {0xC000000000000000ull, 0x4000, 0}, 0x077F, {0x0000000000000000ull, 0x8000, 0}, 0x000},      // 3 - 3, rounding down: -0
    {X64_FMUL, {0xC90FDAA22168C235ull, 0x4000, 0}, {0xC90FDAA22168C235ull, 0x4000, 0}, 0x037F, {0x9DE9E64DF22EF2D3ull, 0x4002, 0}, 0x220},      // pi squared
    {X64_FMUL, {0xC90FDAA22168C235ull, 0x4000, 0}, {0xC90FDAA22168C235ull, 0x4000, 0}, 0x027F, {0x9DE9E64DF22EF000ull, 0x4002, 0}, 0x020},      // the same in 53 bits
    {X64_FMUL, {0xC90FDAA22168C235ull, 0x4000, 0}, {0xC90FDAA22168C235ull, 0x4000, 0}, 0x007F, {0x9DE9E60000000000ull, 0x4002, 0}, 0x020},      // in 24 bits
    {X64_FMUL, {0xC90FDAA22168C235ull, 0x4000, 0}, {0xC90FDAA22168C235ull, 0xC000, 0}, 0x0B7F, {0x9DE9E64DF22EF2D2ull, 0xC002, 0}, 0x020},      // negative, upwards: towards zero
    {X64_FDIV, {0x8000000000000000ull, 0x3FFF, 0}, {0xC000000000000000ull, 0x4000, 0}, 0x037F, {0xAAAAAAAAAAAAAAABull, 0x3FFD, 0}, 0x220},      // 1 / 3
    {X64_FDIV, {0x8000000000000000ull, 0x3FFF, 0}, {0xC000000000000000ull, 0x4000, 0}, 0x077F, {0xAAAAAAAAAAAAAAAAull, 0x3FFD, 0}, 0x020},      // downwards
    {X64_FDIV, {0x8000000000000000ull, 0x4000, 0}, {0xC000000000000000ull, 0x4000, 0}, 0x027F, {0xAAAAAAAAAAAAA800ull, 0x3FFE, 0}, 0x020},      // 2 / 3 in 53 bits
    {X64_FDIV, {0x8000000000000000ull, 0xC000, 0}, {0xC000000000000000ull, 0x4000, 0}, 0x0F7F, {0xAAAAAAAAAAAAAAAAull, 0xBFFE, 0}, 0x020},      // -2 / 3 cut
    {X64_FMUL, {0xFFFFFFFFFFFFFFFFull, 0x7FFE, 0}, {0x8000000000000000ull, 0x4000, 0}, 0x037F, {0x8000000000000000ull, 0x7FFF, 0}, 0x228},      // overflow
    {X64_FMUL, {0xFFFFFFFFFFFFFFFFull, 0x7FFE, 0}, {0x8000000000000000ull, 0x4000, 0}, 0x077F, {0xFFFFFFFFFFFFFFFFull, 0x7FFE, 0}, 0x028},      // overflow, downwards: the largest number
    {X64_FMUL, {0x8000000000000000ull, 0x0001, 0}, {0xC000000000000000ull, 0x3FFE, 0}, 0x037F, {0x6000000000000000ull, 0x0000, 0}, 0x000},      // a denormal, exact: no underflow
    {X64_FDIV, {0x8000000000000000ull, 0x0001, 0}, {0xC000000000000000ull, 0x4000, 0}, 0x037F, {0x2AAAAAAAAAAAAAABull, 0x0000, 0}, 0x230},      // underflow
    {X64_FMUL, {0x0000000000000001ull, 0x0000, 0}, {0x8000000000000000ull, 0x3FFE, 0}, 0x037F, {0x0000000000000000ull, 0x0000, 0}, 0x032},      // half of the smallest denormal
    {X64_FMUL, {0x0000000000000001ull, 0x0000, 0}, {0x8000000000000000ull, 0x3FFE, 0}, 0x0B7F, {0x0000000000000001ull, 0x0000, 0}, 0x232},      // upwards it stays
    {X64_FDIV, {0x8000000000000000ull, 0x3FFF, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x8000000000000000ull, 0x7FFF, 0}, 0x004},      // 1 / 0
    {X64_FDIV, {0x0000000000000001ull, 0x0000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x8000000000000000ull, 0x7FFF, 0}, 0x004},      // a denormal / 0: only the division counts
    {X64_FDIV, {0x0000000000000000ull, 0x0000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0xC000000000000000ull, 0xFFFF, 0}, 0x001},      // 0 / 0
    {X64_FSUB, {0x8000000000000000ull, 0x7FFF, 0}, {0x8000000000000000ull, 0x7FFF, 0}, 0x037F, {0xC000000000000000ull, 0xFFFF, 0}, 0x001},      // infinity - infinity
    {X64_FMUL, {0x0000000000000000ull, 0x0000, 0}, {0x8000000000000000ull, 0x7FFF, 0}, 0x037F, {0xC000000000000000ull, 0xFFFF, 0}, 0x001},      // 0 * infinity
    {X64_FADD, {0xC000000000000005ull, 0x7FFF, 0}, {0x8000000000000009ull, 0x7FFF, 0}, 0x037F, {0xC000000000000005ull, 0x7FFF, 0}, 0x001},      // two NaNs: the quiet one
    {X64_FADD, {0x8000000000000009ull, 0x7FFF, 0}, {0x8000000000000000ull, 0x3FFF, 0}, 0x037F, {0xC000000000000009ull, 0x7FFF, 0}, 0x001},      // a signalling NaN
    {X64_FMUL, {0xC000000000000005ull, 0x7FFF, 0}, {0x0000000000000001ull, 0x0000, 0}, 0x037F, {0xC000000000000005ull, 0x7FFF, 0}, 0x000},      // a quiet NaN and a denormal: no flag
    {X64_FADD, {0x4000000000000000ull, 0x3FFF, 0}, {0x8000000000000000ull, 0x3FFF, 0}, 0x037F, {0xC000000000000000ull, 0xFFFF, 0}, 0x001},      // no leading 1: refused
    {X64_FADD, {0x8000000000000001ull, 0x0000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x8000000000000001ull, 0x0001, 0}, 0x002},      // a denormal with a leading 1 is a normal number
    {X64_FSQRT, {0x8000000000000000ull, 0x4000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0xB504F333F9DE6484ull, 0x3FFF, 0}, 0x020},      // the root of 2
    {X64_FSQRT, {0x8000000000000000ull, 0x4000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x027F, {0xB504F333F9DE6800ull, 0x3FFF, 0}, 0x220},      // in 53 bits
    {X64_FSQRT, {0x0000000000000000ull, 0x8000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x0000000000000000ull, 0x8000, 0}, 0x000},      // of -0
    {X64_FSQRT, {0x8000000000000000ull, 0xBFFF, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0xC000000000000000ull, 0xFFFF, 0}, 0x001},      // of -1
    {X64_FSQRT, {0x0000000000000001ull, 0x0000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0xB504F333F9DE6484ull, 0x1FE0, 0}, 0x022},      // of the smallest denormal
    {X64_FRNDINT, {0xA000000000000000ull, 0x4000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x8000000000000000ull, 0x4000, 0}, 0x020},      // 2.5
    {X64_FRNDINT, {0xE000000000000000ull, 0x4000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x8000000000000000ull, 0x4001, 0}, 0x220},      // 3.5
    {X64_FRNDINT, {0x8000000000000000ull, 0xBFFD, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x037F, {0x0000000000000000ull, 0x8000, 0}, 0x020},      // -0.25: -0
    {X64_FRNDINT, {0x8000000000000000ull, 0xBFFD, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x077F, {0x8000000000000000ull, 0xBFFF, 0}, 0x220},      // -0.25 downwards: -1
    {X64_FRNDINT, {0xA000000000000000ull, 0x4000, 0}, {0x0000000000000000ull, 0x0000, 0}, 0x0F7F, {0x8000000000000000ull, 0x4000, 0}, 0x020},      // 2.5 cut
};
TEST_CASE(calculations) {
    for (const Calculation& k : kCalculations) {
        X64Context c = fresh({k.a, k.b}, k.control);
        if (k.operation < X64_FSQRT) x64_farith(c, k.operation, false, 0, 1);
        else if (k.operation == X64_FSQRT) x64_fsqrt(c);
        else x64_frndint(c);
        const bool right = same(x64_st(c, 0), k.result) && c.fsw == k.status;
        if (!right) { std::printf("  row %d\n", int(&k - kCalculations)); show("a", k.a, k.control); show("b", k.b, k.control); show("got", x64_st(c, 0), c.fsw); show("not", k.result, k.status); }
        CHECK(right);
        CHECK(same(x64_st(c, 1), k.b) || k.operation >= X64_FSQRT);
        if (k.operation == X64_FSUB || k.operation == X64_FDIV) {              // the same with the operands changed over
            c = fresh({k.b, k.a}, k.control);
            x64_farith(c, k.operation, true, 0, 1);
            CHECK(same(x64_st(c, 0), k.result) && c.fsw == k.status);
        }
    }
}

// ---------------------------------------------------------------------------------------------------- a C library
// strtold: nineteen digits are exact in 64 bits, and so is 10^18, so one division rounds once. The double under it is the one that strtod gives.
TEST_CASE(digits_in) {
    static constexpr struct { const char* digits; double value; } kNumbers[] = {
        {"3141592653589793238", 3.141592653589793238}, {"1797693134862315708", 1.797693134862315708}, {"2225073858507201383", 2.225073858507201383}, {"1000000000000000055", 1.000000000000000055},
        {"9007199254740993000", 9.007199254740993000}, {"4940656458412465442", 4.940656458412465442}, {"1234567890123456789", 1.234567890123456789}, {"9999999999999999999", 9.999999999999999999}};
    for (const auto& k : kNumbers) {
        X64Context c = fresh({number(10), X64F80{}});                          // st(0) = 10, st(1) = the sum
        uint64_t whole = 0;
        for (const char* p = k.digits; *p; ++p) {
            whole = whole * 10 + uint64_t(*p - '0');
            x64_farith(c, X64_FMUL, false, 1, 0);
            x64_fld(c, number(*p - '0'));
            x64_farith(c, X64_FADD, false, 2, 0);
            x64_st_pop(c);
        }
        CHECK_EQ(c.fsw & X64_X87_PE, 0);
        x64_st_pop(c);
        X64F80 sum = x64_st(c, 0);
        CHECK_EQ(sum.m >> (0x3FFF + 63 - sum.se), whole);
        x64_farith_with(c, X64_FDIV, false, number(1000000000000000000));
        CHECK_EQ(x64_fst_float<uint64_t>(c), bits_of(k.value));
    }
}
// printf: a double times a power of ten, as eighteen decimal digits.
static std::string printed(double v, int64_t scale) {
    X64Context c = fresh({of(v)});
    x64_farith_with(c, X64_FMUL, false, number(scale));
    uint8_t bytes[10];
    x64_fbst(c, reinterpret_cast<uint64_t>(bytes));
    std::string s = bytes[9] ? "-" : "";
    for (int i = 8; i >= 0; --i) { s += char('0' + (bytes[i] >> 4)); s += char('0' + (bytes[i] & 15)); }
    x64_fbld(c, reinterpret_cast<uint64_t>(bytes));                            // and back
    uint8_t again[10];
    x64_fbst(c, reinterpret_cast<uint64_t>(again));
    CHECK(std::memcmp(bytes, again, 10) == 0);
    return s;
}
TEST_CASE(digits_out) {
    CHECK_STR(printed(0.1, 100000000000000000).c_str(), "010000000000000001");
    CHECK_STR(printed(-3.141592653589793, 10000000000000000).c_str(), "-031415926535897931");
    CHECK_STR(printed(0.0, 1).c_str(), "000000000000000000");
    CHECK_STR(printed(1.0 / 3.0, 100000000000000000).c_str(), "033333333333333331");
    CHECK_STR(printed(123456789.0, 1).c_str(), "000000000123456789");
    uint8_t bytes[10];
    static constexpr uint8_t kNoAnswer[10] = {0, 0, 0, 0, 0, 0, 0, 0xC0, 0xFF, 0xFF};
    for (const X64F80 v : {number(1000000000000000000), kX64Indefinite, x64_f80(false, 0x7FFF, kX64F80One)}) {
        X64Context c = fresh({v});
        x64_fbst(c, reinterpret_cast<uint64_t>(bytes));
        CHECK(std::memcmp(bytes, kNoAnswer, 10) == 0);
        CHECK_EQ(c.fsw, X64_X87_IE);
    }
}

// fmod and remainder: ask again until C2 is clear.
struct Remainder { X64F80 a, b; bool nearest; int times; X64F80 result; uint16_t status; };
static const Remainder kRemainders[] = {
    {{0x8000000000000000ull, 0x4063, 0}, {0xC000000000000000ull, 0x4000, 0}, false, 2, {0x8000000000000000ull, 0x3FFF, 0}, 0x0300},      // 2^100 by 3
    {{0x8000000000000000ull, 0x4063, 0}, {0xC000000000000000ull, 0x4000, 0}, true, 2, {0x8000000000000000ull, 0x3FFF, 0}, 0x0300},      // the nearest quotient
    {{0xBF21E44003ACDD2Dull, 0x43E3, 0}, {0xC90FDAA22168C235ull, 0x4000, 0}, false, 20, {0x91738741E00B84B3ull, 0x4000, 0}, 0x0200},      // 10^300 by pi
    {{0x8800000000000000ull, 0x4003, 0}, {0xA000000000000000ull, 0x4001, 0}, false, 1, {0x8000000000000000ull, 0x4000, 0}, 0x4200},      // 17 by 5: 3, rest 2
    {{0x8800000000000000ull, 0x4003, 0}, {0xA000000000000000ull, 0x4001, 0}, true, 1, {0x8000000000000000ull, 0x4000, 0}, 0x4200},      // the same
    {{0xE000000000000000ull, 0xC001, 0}, {0x8000000000000000ull, 0x4000, 0}, false, 1, {0x8000000000000000ull, 0xBFFF, 0}, 0x4200},      // -7 by 2: -3, rest -1
    {{0xE000000000000000ull, 0xC001, 0}, {0x8000000000000000ull, 0x4000, 0}, true, 1, {0x8000000000000000ull, 0x3FFF, 0}, 0x0100},      // -4, rest 1
    {{0xA000000000000000ull, 0x4001, 0}, {0x8000000000000000ull, 0x4000, 0}, true, 1, {0x8000000000000000ull, 0x3FFF, 0}, 0x4000},      // 5 by 2: a tie, 2
    {{0xFFFFFFFFFFFFFFFFull, 0x7FFE, 0}, {0x0000000000000003ull, 0x0000, 0}, false, 3, {0x0000000000000000ull, 0x0000, 0}, 0x0002},      // the largest number by three of the smallest
};
TEST_CASE(remainders) {
    for (const Remainder& k : kRemainders) {
        X64Context c = fresh({k.a, k.b});
        int times = 0;
        do { x64_fprem(c, k.nearest); ++times; } while ((c.fsw & X64_X87_C2) && times < 1000);
        CHECK_VALUE(x64_st(c, 0), k.result);
        CHECK_EQ(times, k.times);
        CHECK_EQ(c.fsw, k.status);
    }
}

// ---------------------------------------------------------------------------------------------------- conversions
struct Narrowed { X64F80 v; uint32_t single; uint16_t single_status; uint64_t wide; uint16_t wide_status; };
static const Narrowed kNarrowed[] = {
    {{0xFFFFFFFFFFFFFFFFull, 0x7FFE, 0}, 0x7F800000u, 0x228, 0x7FF0000000000000ull, 0x228},      // the largest number
    {{0xFFFFFF8000000000ull, 0x407E, 0}, 0x7F800000u, 0x228, 0x47EFFFFFF0000000ull, 0x000},      // half a unit above the largest float: a tie, up
    {{0xFFFFFF7FFFFFFFFFull, 0x407E, 0}, 0x7F7FFFFFu, 0x020, 0x47EFFFFFF0000000ull, 0x220},      // just below it
    {{0x8000000000000000ull, 0x3F6A, 0}, 0x00000001u, 0x000, 0x36A0000000000000ull, 0x000},      // the smallest denormal float
    {{0x8000000000000000ull, 0x3F69, 0}, 0x00000000u, 0x030, 0x3690000000000000ull, 0x000},      // half of it: a tie, down
    {{0x8000000000000001ull, 0x3F69, 0}, 0x00000001u, 0x230, 0x3690000000000000ull, 0x020},      // and a bit more
    {{0xFFFFFFFFFFFFFFFFull, 0x3F80, 0}, 0x00800000u, 0x220, 0x3810000000000000ull, 0x220},      // just below the smallest normal float
    {{0xCCCCCCCCCCCCCCCDull, 0x3FFB, 0}, 0x3DCCCCCDu, 0x220, 0x3FB999999999999Aull, 0x220},      // 0.1
    {{0x8000200000000000ull, 0x7FFF, 0}, 0x7FC00020u, 0x001, 0x7FF8000400000000ull, 0x001},      // a signalling NaN
    {{0x8000000000000000ull, 0x3BCC, 0}, 0x00000000u, 0x030, 0x0000000000000000ull, 0x030},      // half of the smallest denormal double: a tie, down
    {{0xFFFFFFFFFFFFFFFFull, 0x3C00, 0}, 0x00000000u, 0x030, 0x0010000000000000ull, 0x220},      // just below the smallest normal double
};
TEST_CASE(floats_and_doubles) {
    for (const Narrowed& k : kNarrowed) {
        X64Context c = fresh({k.v});
        CHECK_EQ(x64_fst_float<uint32_t>(c), k.single);
        CHECK_EQ(c.fsw, k.single_status);
        c = fresh({k.v});
        CHECK_EQ(x64_fst_float<uint64_t>(c), k.wide);
        CHECK_EQ(c.fsw, k.wide_status);
    }
    X64Context c = fresh();
    x64_fld_float(c, x64_f80_from_f32(0x00000001u));                           // 2^-149
    CHECK_VALUE(x64_st(c, 0), x64_f80(false, 0x3FFF - 149, kX64F80One));
    CHECK_EQ(c.fsw, X64_X87_DE);
    x64_fnclex(c);
    x64_fld_float(c, x64_f80_from_f64(0x800FFFFFFFFFFFFFull));                 // the largest denormal, negative
    CHECK_VALUE(x64_st(c, 0), x64_f80(true, 0x3FFF - 1023, 0xFFFFFFFFFFFFF000ull));
    CHECK_EQ(c.fsw, X64_X87_DE);
    x64_fnclex(c);
    x64_fld_float(c, x64_f80_from_f32(0x7F800001u));                           // a signalling NaN becomes quiet
    CHECK_VALUE(x64_st(c, 0), (X64F80{0xC000010000000000ull, 0x7FFF, 0}));
    CHECK_EQ(c.fsw, X64_X87_IE);
    for (const double v : {1.0, -2.5, 1e308, 2.2250738585072014e-308, 5e-324, 0.1}) { c = fresh({of(v)}); CHECK_EQ(x64_fst_float<uint64_t>(c), bits_of(v)); CHECK_EQ(c.fsw, 0); }
    // all 80 bits come back from memory, of patterns that no instruction makes too
    for (const X64F80 v : {X64F80{0x0123456789ABCDEFull, 0x7FFF, 0}, X64F80{1, 0x8000, 0}, X64F80{0x8000000000000009ull, 0xFFFF, 0}, X64F80{0x4000000000000000ull, 0x1234, 0}}) {
        uint8_t bytes[16];
        std::memset(bytes, 0xAA, sizeof bytes);
        c = fresh({v});
        x64_fst_f80(c, reinterpret_cast<uint64_t>(bytes + 1));
        CHECK(bytes[0] == 0xAA && bytes[11] == 0xAA);
        CHECK_VALUE(x64_f80_load(reinterpret_cast<uint64_t>(bytes + 1)), v);
        CHECK_EQ(c.fsw, 0);
    }
}
TEST_CASE(integers) {
    const X64F80 half_above_32767 = {0xFFFF000000000000ull, 0x400D, 0}, half_below_2_31 = {0xFFFFFFFF00000000ull, 0x401D, 0}, two_63 = {kX64F80One, 0x403E, 0};
    const auto rounded = X64_X87_PE | X64_X87_C1;
    X64Context c = fresh({half_above_32767});
    CHECK_EQ(x64_fist<int16_t>(c), INT16_MIN); CHECK_EQ(c.fsw, X64_X87_IE);    // rounds to 32768, which does not fit
    c = fresh({half_above_32767});
    CHECK_EQ(x64_fisttp<int16_t>(c), 32767); CHECK_EQ(c.fsw, X64_X87_PE);
    CHECK_EQ(x64_fist<int32_t>(c), 32768); CHECK_EQ(c.fsw, rounded);
    c = fresh({half_below_2_31});
    CHECK_EQ(x64_fist<int32_t>(c), INT32_MIN); CHECK_EQ(c.fsw, X64_X87_IE);
    c = fresh({half_below_2_31});
    CHECK_EQ(x64_fisttp<int32_t>(c), INT32_MAX);
    CHECK_EQ(x64_fist<int64_t>(c), int64_t(1) << 31);
    c = fresh({two_63});
    CHECK_EQ(x64_fist<int64_t>(c), INT64_MIN); CHECK_EQ(c.fsw, X64_X87_IE);
    c = fresh({x64_f80_with_sign(two_63, true)});
    CHECK_EQ(x64_fist<int64_t>(c), INT64_MIN); CHECK_EQ(c.fsw, 0);             // that one fits
    CHECK_EQ(x64_fist<int32_t>(c), INT32_MIN); CHECK_EQ(c.fsw, X64_X87_IE);
    for (const int64_t v : {int64_t(0), int64_t(1), int64_t(-1), INT64_MAX, INT64_MIN, int64_t(-123456789012345678)}) { c = fresh({number(v)}); CHECK_EQ(x64_fist<int64_t>(c), v); CHECK_EQ(c.fsw, 0); }
    struct { double v; uint16_t control; int32_t result; } const kRoundings[] = {{2.5, kNearest, 2}, {3.5, kNearest, 4}, {-2.5, kNearest, -2}, {2.5, kDown, 2}, {-2.5, kDown, -3}, {2.5, 0x0B7F, 3},
                                                                                {-2.5, 0x0B7F, -2}, {2.9, kCut, 2}, {-2.9, kCut, -2}, {0.4, 0x0B7F, 1}, {-0.4, kDown, -1}};
    for (const auto& k : kRoundings) { c = fresh({of(k.v)}, k.control); CHECK_EQ(x64_fist<int32_t>(c), k.result); }
    for (const X64F80 v : {kX64Indefinite, x64_f80(false, 0x7FFF, kX64F80One), X64F80{1, 0x3FFF, 0}}) { c = fresh({v}); CHECK_EQ(x64_fist<int32_t>(c), INT32_MIN); CHECK_EQ(c.fsw, X64_X87_IE); }
}

// ---------------------------------------------------------------------------------------------------- the stack and its words
TEST_CASE(stack) {
    X64Context c = fresh();
    for (int i = 1; i <= 8; ++i) x64_fld(c, number(i));
    CHECK_EQ(c.ftop, 0); CHECK_EQ(c.ftag, 0xFF); CHECK_EQ(c.fsw, 0);
    CHECK_VALUE(x64_st(c, 7), number(1));
    x64_fld(c, number(9));                                                     // one too many
    CHECK_VALUE(x64_st(c, 0), kX64Indefinite);
    CHECK_EQ(c.fsw, X64_X87_STACK | X64_X87_C1);
    CHECK_VALUE(x64_st(c, 1), number(8));
    x64_fninit(c);
    x64_farith(c, X64_FADD, false, 0, 1);                                      // nothing there
    CHECK_VALUE(x64_st(c, 0), kX64Indefinite);
    CHECK_EQ(c.fsw, X64_X87_STACK); CHECK_EQ(c.ftag, 1);
    c = fresh({number(1), number(2), number(3)});
    x64_fxch(c, 2);
    CHECK_VALUE(x64_st(c, 0), number(3)); CHECK_VALUE(x64_st(c, 2), number(1));
    x64_fcmov(c, 1, false); CHECK_VALUE(x64_st(c, 0), number(3));
    x64_fcmov(c, 1, true); CHECK_VALUE(x64_st(c, 0), number(2));
    x64_fchs(c); CHECK_VALUE(x64_st(c, 0), number(-2));
    x64_fabs(c); CHECK_VALUE(x64_st(c, 0), number(2));
    x64_fincstp(c); x64_fdecstp(c); CHECK_VALUE(x64_st(c, 0), number(2));
    x64_ffree(c, 1); CHECK_EQ(x64_x87_tag_word(c), 0x33FF);                    // physical 5 and 7 are numbers, 6 is free, as 0 to 4 are
}
TEST_CASE(compares) {
    const X64F80 nan = {0xC000000000000001ull, 0x7FFF, 0}, infinity = x64_f80(false, 0x7FFF, kX64F80One), denormal = {5, 0, 0};
    struct { X64F80 a, b; bool quiet; uint32_t status; } const kCases[] = {
        {number(1), number(2), false, X64_X87_C0}, {number(2), number(1), false, 0}, {number(-3), number(-3), false, X64_X87_C3}, {number(-2), number(1), false, X64_X87_C0}, {number(-2), number(-1), false, X64_X87_C0},
        {X64F80{}, X64F80{0, 0x8000, 0}, false, X64_X87_C3}, {infinity, number(5), false, 0}, {x64_f80_with_sign(infinity, true), number(-5), false, X64_X87_C0},
        {denormal, X64F80{}, false, X64_X87_DE}, {nan, number(1), false, X64_X87_UNORDERED | X64_X87_IE}, {nan, number(1), true, X64_X87_UNORDERED}, {number(1), X64F80{kX64F80One | 1, 0x7FFF, 0}, true, X64_X87_UNORDERED | X64_X87_IE},
        {X64F80{kX64F80One, 0, 0}, X64F80{kX64F80One, 1, 0}, false, X64_X87_C3 | X64_X87_DE}};
    for (const auto& k : kCases) {
        X64Context c = fresh({k.a, k.b});
        x64_fcom(c, 1, k.quiet);
        CHECK_EQ(c.fsw, k.status);
        c = fresh({k.a, k.b});
        c.of = c.sf = c.af = 1;
        x64_fcomi(c, 1, k.quiet, ~0u);
        CHECK(c.cf == (k.status >> 8 & 1) && c.pf == (k.status >> 10 & 1) && c.zf == (k.status >> 14 & 1) && !c.of && !c.sf && !c.af);
        CHECK_EQ(c.fsw, k.status & 0x3F);
    }
    X64Context c = fresh({number(1), number(1)});
    c.cf = 1; c.of = 1;
    x64_fcomi(c, 1, false, X64_F_ZF);                                          // flags that nobody reads stay
    CHECK(c.zf && c.cf && c.of);
    static constexpr struct { X64F80 v; uint32_t kind; } kKinds[] = {{{0, 0x8000, 0}, X64_X87_C3 | X64_X87_C1}, {{5, 0, 0}, X64_X87_C3 | X64_X87_C2}, {{kX64F80One, 0x3FFF, 0}, X64_X87_C2},
        {{kX64F80One, 0xFFFF, 0}, X64_X87_C2 | X64_X87_C0 | X64_X87_C1}, {{kX64F80One | 1, 0x7FFF, 0}, X64_X87_C0}, {{1, 0x3FFF, 0}, 0}};
    for (const auto& k : kKinds) { c = fresh({k.v}); x64_fxam(c); CHECK_EQ(c.fsw, k.kind); }
    x64_ffree(c, 0); x64_fxam(c); CHECK_EQ(c.fsw, X64_X87_C3 | X64_X87_C0);
}
TEST_CASE(words) {
    X64Context c = fresh({number(1), X64F80{}, kX64Indefinite});
    x64_farith_with(c, X64_FDIV, false, number(3));
    CHECK_EQ(x64_fnstsw(c), 5 << 11 | X64_X87_PE | X64_X87_C1);
    c.fcw = 0x035F;                                                            // "inexact" is no longer masked: the summary says that something waits
    CHECK_EQ(x64_fnstsw(c), 0x8080 | 5 << 11 | X64_X87_PE | X64_X87_C1);
    CHECK_EQ(x64_x87_tag_word(c), 0x93FF);                                     // a number in 5, zero in 6, a NaN in 7
    uint8_t area[128];
    std::memset(area, 0xAA, sizeof area);
    const uint64_t at = reinterpret_cast<uint64_t>(area + 2);
    const X64Context before = c;
    x64_fnstenv<uint32_t>(c, at);
    CHECK_EQ(c.fcw, 0x037F);
    const uint32_t expected[7] = {0xFFFF035F, 0xFFFFAAA0, 0xFFFF93FF, 0, 0, 0, 0xFFFF0000};
    CHECK(std::memcmp(area + 2, expected, 28) == 0 && area[1] == 0xAA && area[30] == 0xAA);
    c = before;
    x64_fnsave<uint32_t>(c, at);
    CHECK(std::memcmp(area + 2, expected, 28) == 0 && area[109] != 0xAA && area[110] == 0xAA);
    CHECK(c.fcw == 0x037F && c.fsw == 0 && c.ftop == 0 && c.ftag == 0);
    x64_frstor<uint32_t>(c, at);
    CHECK(c.fcw == before.fcw && c.fsw == before.fsw && c.ftop == before.ftop && c.ftag == before.ftag);
    for (unsigned i = 0; i < 3; ++i) CHECK_VALUE(x64_st(c, i), x64_st(before, i));
    c = before;
    x64_fnsave<uint16_t>(c, at);                                               // 14 and 80 bytes
    X64Context d = fresh({number(7)});
    x64_frstor<uint16_t>(d, at);
    CHECK(d.fcw == before.fcw && x64_fnstsw(d) == x64_fnstsw(before) && d.ftag == before.ftag);
    for (unsigned i = 0; i < 3; ++i) CHECK_VALUE(x64_st(d, i), x64_st(before, i));
    x64_fldcw(c, 0xFFFF); CHECK_EQ(c.fcw, 0x1F7F);
    x64_fldcw(c, 0); CHECK_EQ(c.fcw, 0x0040);
}

// ---------------------------------------------------------------------------------------------------- scaling
TEST_CASE(scaling) {
    X64Context c = fresh({of(1.5), of(10.9)});
    x64_fscale(c); CHECK_VALUE(x64_st(c, 0), number(1536));
    c = fresh({of(1.5), of(-3.9)});
    x64_fscale(c); CHECK_VALUE(x64_st(c, 0), of(0.1875));
    c = fresh({number(1), number(-16445)});
    x64_fscale(c); CHECK_VALUE(x64_st(c, 0), (X64F80{1, 0, 0})); CHECK_EQ(c.fsw, 0);                       // the smallest denormal, exact
    c = fresh({number(3), number(-16447)});
    x64_fscale(c); CHECK_VALUE(x64_st(c, 0), (X64F80{1, 0, 0})); CHECK_EQ(c.fsw, X64_X87_UE | X64_X87_PE | X64_X87_C1);
    c = fresh({number(1), number(20000)});
    x64_fscale(c); CHECK_VALUE(x64_st(c, 0), x64_f80(false, 0x7FFF, kX64F80One)); CHECK_EQ(c.fsw, X64_X87_OE | X64_X87_PE | X64_X87_C1);
    c = fresh({of(-40.0)});
    x64_fxtract(c); CHECK_VALUE(x64_st(c, 0), of(-1.25)); CHECK_VALUE(x64_st(c, 1), number(5)); CHECK_EQ(c.ftag, 0xC0);
    c = fresh({X64F80{1, 0, 0}});
    x64_fxtract(c); CHECK_VALUE(x64_st(c, 0), number(1)); CHECK_VALUE(x64_st(c, 1), number(-16445)); CHECK_EQ(c.fsw, X64_X87_DE);
}

// ---------------------------------------------------------------------------------------------------- the functions that are not exact
// To 2^-48 of the value that a processor gave. The arguments are beyond a double's range where the unit goes further than the host's functions.
static bool near_to(const X64F80& a, const X64F80& b) {
    const bool right = a.se == b.se && (a.m > b.m ? a.m - b.m : b.m - a.m) <= 1 << 15;
    if (!right) { show("got", a, 0); show("not near", b, 0); }
    return right;
}
TEST_CASE(functions) {
    static constexpr struct { X64F80 x, sine, cosine; } kAngles[] = {
        {{0x8000000000000000ull, 0x3FFF, 0}, {0xD76AA47848677021ull, 0x3FFE, 0}, {0x8A51407DA8345C92ull, 0x3FFE, 0}},                      // 1
        {{0xA000000000000000ull, 0xC000, 0}, {0x9935786E7E558405ull, 0xBFFE, 0}, {0xCD17BF7C2C5BE959ull, 0xBFFE, 0}},                      // -2.5
        {{0x8000000000000000ull, 0x403D, 0}, {0xB506A9DD559CF157ull, 0xBFFE, 0}, {0xB5033C867715345Aull, 0xBFFE, 0}},                      // 2^62: with the processor's pi, which has 66 bits
        {{0xDE0B6B3A76400010ull, 0x403A, 0}, {0xDF1921A383167709ull, 0xBFFD, 0}, {0xE66B3363D52C685Aull, 0x3FFE, 0}},                      // 10^18 + 1
        {{0xC90FDAA22168C235ull, 0x4000, 0}, {0x8000000000000000ull, 0xBFBF, 0}, {0x8000000000000000ull, 0xBFFF, 0}},                      // the pi of 64 bits: what it lacks
        {{0x8000000000000000ull, 0x1000, 0}, {0x8000000000000000ull, 0x1000, 0}, {0x8000000000000000ull, 0x3FFF, 0}}};                     // 2^-12287
    for (const auto& k : kAngles) {
        X64Context c = fresh({k.x});
        x64_ftrig(c, X64_SIN); CHECK(near_to(x64_st(c, 0), k.sine)); CHECK_EQ(c.fsw, X64_X87_PE); CHECK_EQ(c.ftop, 7);
        c = fresh({k.x});
        x64_ftrig(c, X64_COS); CHECK(near_to(x64_st(c, 0), k.cosine));
        c = fresh({k.x});
        x64_ftrig(c, X64_SINCOS); CHECK(near_to(x64_st(c, 1), k.sine)); CHECK(near_to(x64_st(c, 0), k.cosine)); CHECK_EQ(c.ftop, 6);
    }
    X64Context c = fresh({number(1)});
    x64_ftrig(c, X64_TAN); CHECK(near_to(x64_st(c, 1), {0xC75922E5F71D2DC6ull, 0x3FFF, 0})); CHECK_VALUE(x64_st(c, 0), number(1));
    const X64F80 two_63 = {kX64F80One, 0x403E, 0};
    c = fresh({two_63});
    x64_ftrig(c, X64_SINCOS); CHECK_VALUE(x64_st(c, 0), two_63); CHECK_EQ(c.fsw, X64_X87_C2); CHECK_EQ(c.ftop, 7);                      // too large: left alone

    using Function = void (*)(X64Context&);
    static constexpr struct { Function f; X64F80 x, y, result; } kOfTwo[] = {
        {&x64_fpatan, {0x8000000000000000ull, 0x4000, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0xED63382B0DDA7B45ull, 0x3FFD, 0}},          // the angle of (2, 1)
        {&x64_fpatan, {0x8000000000000000ull, 0xC000, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0xAB63739CBFAD72CCull, 0x4000, 0}},          // (-2, 1)
        {&x64_fpatan, {0x8000000000000000ull, 0x3FFF, 0}, {0xC000000000000000ull, 0xC000, 0}, {0x9FE0BB5BD42AFFECull, 0xBFFF, 0}},          // (1, -3)
        {&x64_fpatan, {0x8000000000000000ull, 0xBFFF, 0}, {0xC000000000000000ull, 0x4000, 0}, {0xF23EF9E86EA6847Eull, 0x3FFF, 0}},          // (-1, 3)
        {&x64_fpatan, {0xD515C4344C1E8EF3ull, 0x4BAC, 0}, {0x9C3D73864F3805C0ull, 0x0C17, 0}, {0xBBB4DF56BAF62972ull, 0x0069, 0}},          // (10^900, 10^-4000)
        {&x64_fpatan, {0x8000000000000000ull, 0xBFFF, 0}, {0, 0, 0}, {0xC90FDAA22168C235ull, 0x4000, 0}},                                    // (-1, 0): pi
        {&x64_fyl2x, {0xA000000000000000ull, 0x4002, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0xD49A784BCD1B8AFEull, 0x4000, 0}},           // log2(10)
        {&x64_fyl2x, {0xD1BA8323FE558C61ull, 0x73E6, 0}, {0xB17217F7D1CF79ACull, 0x3FFE, 0}, {0x8FE95C8A78A8B80Full, 0x400C, 0}},           // log(10^4000)
        {&x64_fyl2x, {0x8000000000000000ull, 0x4009, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0xA000000000000000ull, 0x4002, 0}},           // log2(1024)
        {&x64_fyl2x, {0x8000000000000001ull, 0x3FFF, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0xB8AA3B295C17F0BBull, 0x3FC0, 0}},           // log2(1 + 2^-63)
        {&x64_fyl2x, {0x0000000663278E62ull, 0x0000, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0x8034A64AB5CF8876ull, 0xC00D, 0}},           // log2 of a denormal
        {&x64_fyl2xp1, {0x8000000000000000ull, 0x3FFD, 0}, {0x8000000000000000ull, 0x3FFF, 0}, {0xA4D3C25E68DC57F2ull, 0x3FFD, 0}},         // log2(1.25)
        {&x64_fyl2xp1, {0x8000000000000000ull, 0x3FAF, 0}, {0xC000000000000000ull, 0x4000, 0}, {0x8A7FAC5F0511F48Dull, 0x3FB1, 0}},         // 3 log2(1 + 2^-80)
        {&x64_fyl2xp1, {0xCCCCCCCCCCCCCCCDull, 0xBFFB, 0}, {0xC000000000000000ull, 0xC000, 0}, {0xE97A0C636C86AC5Cull, 0x3FFD, 0}}};        // -3 log2(0.9)
    for (const auto& k : kOfTwo) { c = fresh({k.x, k.y}); k.f(c); CHECK(near_to(x64_st(c, 0), k.result)); CHECK_EQ(c.ftop, 7); CHECK_EQ(c.ftag, 0x80); CHECK((c.fsw & ~uint32_t(X64_X87_DE)) == X64_X87_PE); }

    static constexpr struct { X64F80 x, result; } kPowers[] = {{{0x8000000000000000ull, 0x3FFE, 0}, {0xD413CCCFE7799211ull, 0x3FFD, 0}}, {{0xC000000000000000ull, 0xBFFE, 0}, {0xCF901F5CE48EAD21ull, 0xBFFD, 0}},
        {{0x8000000000000000ull, 0x3FCD, 0}, {0xB17217F7D1CF890Cull, 0x3FCC, 0}}, {{0x8000000000000000ull, 0x3FFF, 0}, {0x8000000000000000ull, 0x3FFF, 0}}, {{0x8000000000000000ull, 0xBFFF, 0}, {0x8000000000000000ull, 0xBFFE, 0}}};
    for (const auto& k : kPowers) { c = fresh({k.x}); x64_f2xm1(c); CHECK(near_to(x64_st(c, 0), k.result)); }       // 2^x - 1 of 1/2, -3/4, 2^-50, 1, -1
    c = fresh({X64F80{}, number(3)});
    x64_fyl2x(c); CHECK_VALUE(x64_st(c, 0), x64_f80(true, 0x7FFF, kX64F80One)); CHECK_EQ(c.fsw, X64_X87_ZE);          // log2(0)
}

TEST_MAIN_BEGIN
    RUN(calculations);
    RUN(digits_in);
    RUN(digits_out);
    RUN(remainders);
    RUN(floats_and_doubles);
    RUN(integers);
    RUN(stack);
    RUN(compares);
    RUN(words);
    RUN(scaling);
    RUN(functions);
TEST_MAIN_END
