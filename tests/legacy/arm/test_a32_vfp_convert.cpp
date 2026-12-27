// Conversions and comparisons of vfp.h against the exact model (a32/vfp/model.hpp), in every mode, and against Table 20-5 of the processor's manual.
#include "a32/vfp/inputs.hpp"
#include "nue_legacy/arm/a32/vfp.h"
#include "nue_test.h"

using namespace nue::legacy::arm;
using namespace vfp_test;

namespace {

A32Core g_core;

void compare(Complaints& bad, uint32_t mode, uint64_t m, uint64_t got, uint32_t fpscr, uint64_t wanted, const Vfp& console) {
    if (got != wanted || fpscr != (mode | (console.fpscr & kKept))) bad(mode, 0, 0, m, got, fpscr & 0xFF, wanted, console.fpscr & kKept);
}
// Edges, and numbers around them.
std::vector<uint64_t> many(Format f, uint64_t seed) {
    std::vector<uint64_t> v = edges(f);
    const size_t first = v.size();
    Random random(seed);
    for (int k = 0; k < 8000; ++k) v.push_back(random_near(f, v[random.below(uint32_t(first))], random));
    for (int k = 0; k < 4000; ++k) {                                        // between 2^20 and 2^36, where integers end and halves begin to be lost
        const uint64_t exponent = uint64_t(f.bias) + 20 + random.below(16);
        v.push_back(exponent << f.fraction | (random() & ((uint64_t(1) << f.fraction) - 1)) | (random() & sign_of(f)));
    }
    for (int k = 0; k < 2000; ++k) {                                        // small ones, whose halves are ties
        const double x = double(int64_t(random.below(64)) - 32) / 2;
        v.push_back(f.bits == 32 ? word<float>(float(x)) : word<double>(x));
    }
    return v;
}

template <class F> void integers() {
    constexpr Format f = Kind<F>::format;
    const std::vector<uint64_t> all = many(f, 5);
    Complaints bad{"float to integer"};
    for (const uint32_t mode : modes()) {
        const Mode host(g_core.c, mode);
        for (const uint64_t m : all) {
            for (const bool has_sign : {false, true}) for (const bool by_mode : {false, true}) {
                uint32_t fpscr = mode;
                const F x = number<F>(m);
                const uint32_t got = has_sign ? (by_mode ? a32_vcvtr_s32(x, fpscr) : a32_vcvt_s32(x, fpscr)) : by_mode ? a32_vcvtr_u32(x, fpscr) : a32_vcvt_u32(x, fpscr);
                Vfp console(mode);
                const uint32_t wanted = console.to_integer(f, m, has_sign, by_mode);
                compare(bad, mode, m, got, fpscr, wanted, console);
            }
        }
    }
    CHECK_EQ(bad.count, 0);
}
template <class F> void from_integers() {
    std::vector<uint32_t> all = {0, 1, 2, 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0xFFFFFF80, 0xFFFFFF7F, 0x01000000, 0x01000001, 0x01000002, 0x01000003, 0xFEFFFFFF, 0x02000003, 0x7FFFFFC0, 0x7FFFFFBF};
    Random random(3);
    for (int k = 0; k < 8000; ++k) all.push_back(uint32_t(random()) >> random.below(32));
    Complaints bad{"integer to float"};
    for (const uint32_t mode : modes()) {
        const Mode host(g_core.c, mode);
        for (const uint32_t v : all) {
            Vfp a(mode), b(mode);
            compare(bad, mode, v, word<F>(a32_vcvt_from_s32<F>(v, mode)), mode, a.from_integer(Kind<F>::format, v, true), a);
            compare(bad, mode, v, word<F>(a32_vcvt_from_u32<F>(v, mode)), mode, b.from_integer(Kind<F>::format, v, false), b);
        }
    }
    CHECK_EQ(bad.count, 0);
}
template <class F> void comparisons() {
    constexpr Format f = Kind<F>::format;
    const std::vector<uint64_t> all = edges(f);
    Complaints bad{"vcmp"};
    for (const uint32_t mode : modes()) {
        const uint32_t before = mode | 0x90000004;                          // the flags of an earlier comparison go, a cumulative one stays
        const Mode host(g_core.c, mode);
        for (const uint64_t d : all) for (const uint64_t m : all) for (const bool any : {false, true}) {
            uint32_t fpscr = before;
            if (any) a32_vcmpe(number<F>(d), number<F>(m), fpscr);
            else a32_vcmp(number<F>(d), number<F>(m), fpscr);
            Vfp console(before);
            console.compare(f, d, m, any);
            const uint32_t wanted = console.fpscr & ~(kUnderflow | kInexact | kInputTooSmall);
            if (fpscr != wanted) bad(before, d, 0, m, fpscr >> 28, fpscr & 0xFF, wanted >> 28, wanted & 0xFF);
        }
    }
    CHECK_EQ(bad.count, 0);
}

}  // namespace

TEST_CASE(between_the_sizes) {
    Complaints wider{"single to double"}, narrower{"double to single"};
    std::vector<uint64_t> doubles = many(kDouble, 11);
    Random random(12);
    for (int k = 0; k < 20000; ++k) {                                       // in the range of single ones and beyond its ends, with fractions that end halfway
        const uint64_t exponent = uint64_t(1023 - 152) + random.below(152 + 130);
        const uint64_t low = random.below(3) ? random() & 0x1FFFFFFF : uint64_t(1) << 28;
        doubles.push_back(exponent << 52 | (random() & 0xFFFFFE0000000ull) | low | (random() & sign_of(kDouble)));
    }
    for (const uint64_t w : edges(kSingle)) { Vfp exact(0); doubles.push_back(exact.between(kDouble, kSingle, w)); }
    for (const uint32_t mode : modes()) {
        const Mode host(g_core.c, mode);
        for (const uint64_t m : many(kSingle, 13)) {
            uint32_t fpscr = mode;
            Vfp console(mode);
            const uint64_t got = word<double>(a32_vcvt_f64(number<float>(m), fpscr)), wanted = console.between(kDouble, kSingle, m);
            compare(wider, mode, m, got, fpscr, wanted, console);
        }
        for (const uint64_t m : doubles) {
            uint32_t fpscr = mode;
            Vfp console(mode);
            const uint64_t got = word<float>(a32_vcvt_f32(number<double>(m), fpscr)), wanted = console.between(kSingle, kDouble, m);
            compare(narrower, mode, m, got, fpscr, wanted, console);
        }
    }
    CHECK_EQ(wider.count, 0);
    CHECK_EQ(narrower.count, 0);
}
TEST_CASE(to_integers) {
    integers<float>();
    integers<double>();
}
TEST_CASE(from_integers_) {
    from_integers<float>();
    from_integers<double>();
}
TEST_CASE(comparisons_) {
    comparisons<float>();
    comparisons<double>();
}
// Table 20-5, "default results for invalid conversion inputs", and what a mode makes of a half.
TEST_CASE(by_hand) {
    struct Row { uint64_t m; uint32_t plain_u, flag_u, plain_s, flag_s; };
    const Row rows[] = {
        {word(4294967296.0), 0xFFFFFFFF, 1, 0x7FFFFFFF, 1}, {word(4294967295.0), 0xFFFFFFFF, 0, 0x7FFFFFFF, 1}, {word(2147483648.0), 0x80000000, 0, 0x7FFFFFFF, 1},
        {word(2147483647.0), 0x7FFFFFFF, 0, 0x7FFFFFFF, 0}, {word(0.0), 0, 0, 0, 0}, {word(-0.0), 0, 0, 0, 0}, {word(-0.75), 0, 0, 0, 0}, {word(-1.0), 0, 1, 0xFFFFFFFF, 0},
        {word(-2147483648.0), 0, 1, 0x80000000, 0}, {word(-2147483648.5), 0, 1, 0x80000000, 0}, {word(-2147483649.0), 0, 1, 0x80000000, 1}, {0x7FF8000000000000, 0, 1, 0, 1},
        {0xFFF0000000000001, 0, 1, 0, 1}, {0x7FF0000000000000, 0xFFFFFFFF, 1, 0x7FFFFFFF, 1}, {0xFFF0000000000000, 0, 1, 0x80000000, 1},
    };
    const Mode host(g_core.c, kFlush | kDefaultNan);
    for (const Row& row : rows) {
        uint32_t u = 0, s = 0;
        const uint32_t unsigned_result = a32_vcvt_u32(number<double>(row.m), u), signed_result = a32_vcvt_s32(number<double>(row.m), s);
        CHECK_EQ(unsigned_result, row.plain_u);
        CHECK_EQ(u, row.flag_u);
        CHECK_EQ(signed_result, row.plain_s);
        CHECK_EQ(s, row.flag_s);
    }
    const struct { uint32_t rounding; float m; int32_t wanted; } halves[] = {
        {kNearest, 0.5f, 0}, {kNearest, 1.5f, 2}, {kNearest, 2.5f, 2}, {kNearest, -1.5f, -2}, {kNearest, -2.5f, -2}, {kNearest, 0.75f, 1}, {kUp, 0.25f, 1}, {kUp, -0.75f, 0},
        {kDown, 0.75f, 0}, {kDown, -0.25f, -1}, {kToZero, 1.75f, 1}, {kToZero, -1.75f, -1},
    };
    for (const auto& h : halves) {
        uint32_t fpscr = kFlush | kDefaultNan | h.rounding, got;
        { const Mode mode(g_core.c, fpscr); got = a32_vcvtr_s32(h.m, fpscr); }
        CHECK_EQ(int32_t(got), h.wanted);
        CHECK_EQ(fpscr & 0xFF, 0u);
    }
    uint32_t fpscr = kDown | kFlush | kDefaultNan, got;                     // a negative number that is no true zero after rounding is out of range for an unsigned one
    { const Mode mode(g_core.c, fpscr); got = a32_vcvtr_u32(-0.25f, fpscr); }
    CHECK(got == 0 && (fpscr & 0xFF) == kInvalid);
    fpscr = kNearest | kFlush | kDefaultNan;
    { const Mode mode(g_core.c, fpscr); got = a32_vcvtr_u32(-0.25f, fpscr); }
    CHECK(got == 0 && (fpscr & 0xFF) == 0);
}

TEST_MAIN_BEGIN
RUN(between_the_sizes);
RUN(to_integers);
RUN(from_integers_);
RUN(comparisons_);
RUN(by_hand);
TEST_MAIN_END
