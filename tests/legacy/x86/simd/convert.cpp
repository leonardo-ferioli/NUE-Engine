// The conversions between float and integer in the four directions of rounding, against integer arithmetic on the bits of the float.
#include "values.hpp"

using namespace simd_test;

namespace {

enum Direction { Nearest, Down, Up, ToZero };
constexpr uint32_t kModes[4] = {kNearest, kDown, kUp, kToZero};

// `whole` and what is left of it, `rest` of `one`, become an integer.
int64_t rounded(uint64_t whole, uint64_t rest, uint64_t one, bool negative, Direction direction) {
    bool more = false;
    switch (direction) {
    case Nearest: more = rest > one / 2 || (rest == one / 2 && rest != 0 && whole % 2 == 1); break;
    case Down: more = negative && rest != 0; break;
    case Up: more = !negative && rest != 0; break;
    case ToZero: break;
    }
    const int64_t size = int64_t(whole + more);
    return negative ? -size : size;
}
uint32_t to_integer(uint32_t v, Direction direction) {
    const unsigned exponent = v >> 23 & 0xFF;
    const bool negative = v >> 31;
    const uint64_t digits = exponent ? (v & 0x7FFFFF) | 0x800000 : v & 0x7FFFFF;             // times 2^(exponent - 150)
    if (exponent > 150 + 8) return 0x80000000;                                               // 2^32 and more, infinities, NaNs
    int64_t r;
    if (exponent >= 150) r = rounded(digits << (exponent - 150), 0, 1, negative, direction);
    else {
        const unsigned shift = 150 - exponent < 40 ? 150 - exponent : 40;                    // below 2^-16 only "not 0" matters
        r = rounded(digits >> shift, digits & ((uint64_t(1) << shift) - 1), uint64_t(1) << shift, negative, direction);
    }
    return r < INT32_MIN || r > INT32_MAX ? 0x80000000 : uint32_t(int32_t(r));
}
uint32_t to_float(uint32_t v, Direction direction) {
    const bool negative = v >> 31;
    const uint64_t size = negative ? 0x100000000ull - v : v;
    if (!size) return 0;
    unsigned top = 0;
    while (size >> top > 1) ++top;
    uint64_t digits = size << 23 >> top;                                                     // 24 bits of it; what falls out is rounded
    if (top > 23) digits = uint64_t(rounded(size >> (top - 23), size & ((uint64_t(1) << (top - 23)) - 1), uint64_t(1) << (top - 23), negative, direction) * (negative ? -1 : 1));
    if (digits >> 24) { digits /= 2; ++top; }
    return uint32_t(negative) << 31 | (127 + top) << 23 | uint32_t(digits & 0x7FFFFF);
}

std::vector<uint32_t> floats_to_convert() {
    std::vector<uint32_t> v(std::begin(kFloats), std::end(kFloats));
    Random random{6};
    for (int n = 0; n < 50000; ++n) v.push_back(uint32_t(random.next() & 0x807FFFFF) | (124 + random.below(37)) << 23);        // 2^-3 to 2^33
    for (int k = -9; k <= 9; ++k) for (const float part : {0.25f, 0.5f, 0.75f}) v.push_back(bits(float(k) + part));
    return v;
}

TEST_CASE(to_integers) {
    const std::vector<uint32_t> in = floats_to_convert();
    std::vector<uint32_t> one(in.size()), cut(in.size());
    std::vector<uint64_t> two(in.size()), two_cut(in.size());
    Compare by_mode("cvtss2si, cvtps2pi"), truncated("cvttss2si, cvttps2pi");
    for (const Direction direction : {Nearest, Down, Up, ToZero}) {
        with_mode(kModes[direction], [&] {
            for (size_t n = 0; n < in.size(); ++n) {
                const uint64_t pair = uint64_t(in[in.size() - 1 - n]) << 32 | in[n];
                one[n] = sse_cvtss2si(real(in[n]));
                cut[n] = sse_cvttss2si(real(in[n]));
                two[n] = sse_cvtps2pi(pair);
                two_cut[n] = sse_cvttps2pi(pair);
            }
        });
        for (size_t n = 0; n < in.size(); ++n) {
            const uint32_t other = in[in.size() - 1 - n];
            by_mode(in[n], direction, one[n], to_integer(in[n], direction));
            truncated(in[n], direction, cut[n], to_integer(in[n], ToZero));
            by_mode(in[n], other, two[n], uint64_t(to_integer(other, direction)) << 32 | to_integer(in[n], direction));
            truncated(in[n], other, two_cut[n], uint64_t(to_integer(other, ToZero)) << 32 | to_integer(in[n], ToZero));
        }
    }
}

TEST_CASE(to_floats) {
    std::vector<uint32_t> in = {0, 1, 0xFFFFFFFF, 0x7FFFFFFF, 0x80000000, 0x80000001, 0x01000000, 0x01000001, 0x01000002, 0x01000003, 0xFEFFFFFF, 0xFEFFFFFD, 0x7FFFFFBF, 0x7FFFFFC0, 0x7FFFFFC1, 0x00FFFFFF};
    Random random{7};
    for (int n = 0; n < 50000; ++n) in.push_back(uint32_t(int32_t(random.next()) >> random.below(20)));
    std::vector<X86Xmm> one(in.size()), two(in.size());
    const X86Xmm before = words(0xD0D0D0D0, 0xFFC00001, 0x7F800002, 0xD3D3D3D3);             // what is not written stays, bit for bit
    Compare compare("cvtsi2ss, cvtpi2ps");
    for (const Direction direction : {Nearest, Down, Up, ToZero}) {
        with_mode(kModes[direction], [&] {
            for (size_t n = 0; n < in.size(); ++n) {
                one[n] = sse_cvtsi2ss(before, in[n]);
                two[n] = sse_cvtpi2ps(before, uint64_t(in[in.size() - 1 - n]) << 32 | in[n]);
            }
        });
        for (size_t n = 0; n < in.size(); ++n) {
            const uint32_t other = in[in.size() - 1 - n];
            compare(before, words(in[n], direction, 0, 0), one[n], words(to_float(in[n], direction), before.u[1], before.u[2], before.u[3]));
            compare(before, words(in[n], other, direction, 0), two[n], words(to_float(in[n], direction), to_float(other, direction), before.u[2], before.u[3]));
        }
    }
}

// On paper.
TEST_CASE(known) {
    const struct { float v; uint32_t nearest, down, up, cut; } rows[] = {
        {2.5f, 2, 2, 3, 2}, {3.5f, 4, 3, 4, 3}, {-2.5f, uint32_t(-2), uint32_t(-3), uint32_t(-2), uint32_t(-2)}, {-0.25f, 0, uint32_t(-1), 0, 0}, {2147483520.0f, 0x7FFFFF80, 0x7FFFFF80, 0x7FFFFF80, 0x7FFFFF80},
        {2147483648.0f, 0x80000000, 0x80000000, 0x80000000, 0x80000000}, {-2147483648.0f, 0x80000000, 0x80000000, 0x80000000, 0x80000000}, {1e30f, 0x80000000, 0x80000000, 0x80000000, 0x80000000},
    };
    for (const auto& r : rows) {
        const uint32_t want[4] = {r.nearest, r.down, r.up, r.cut};
        for (int n = 0; n < 4; ++n) {
            uint32_t got = 0, cut = 0;
            with_mode(kModes[n], [&] { got = sse_cvtss2si(r.v); cut = sse_cvttss2si(r.v); });
            CHECK_EQ(got, want[n]);
            CHECK_EQ(cut, r.cut);
        }
    }
    CHECK_EQ(sse_cvttss2si(real(0x7FC00000)), 0x80000000u);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(to_integers);
RUN(to_floats);
RUN(known);
TEST_MAIN_END
