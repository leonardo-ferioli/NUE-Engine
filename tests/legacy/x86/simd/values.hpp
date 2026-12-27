// What the tests of MMX and SSE share: values where an instruction goes wrong, random ones, and comparisons that print the operands.
#pragma once
#include "nue_legacy/x86/sse.h"
#include "nue_legacy/x86/x87.h"
#include "nue_test.h"

#include <cstdio>
#include <iterator>
#include <vector>

namespace simd_test {
using namespace nue::legacy::x86;

struct Random {                                                                              // splitmix64
    uint64_t state;
    uint64_t next() {
        uint64_t z = state += 0x9E3779B97F4A7C15ull;
        z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ z >> 27) * 0x94D049BB133111EBull;
        return z ^ z >> 31;
    }
    uint32_t below(uint32_t n) { return uint32_t(next() % n); }
};

inline uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }
inline float real(uint32_t v) { return std::bit_cast<float>(v); }
inline bool is_nan(uint32_t v) { return (v & 0x7FFFFFFF) > 0x7F800000; }
inline X86Xmm words(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { X86Xmm r; r.u[0] = a; r.u[1] = b; r.u[2] = c; r.u[3] = d; return r; }
inline X86Xmm floats(float a, float b, float c, float d) { return words(bits(a), bits(b), bits(c), bits(d)); }
inline bool same_bits(const X86Xmm& a, const X86Xmm& b) { return a.q[0] == b.q[0] && a.q[1] == b.q[1]; }

// Floats by their bits: zeros, denormals, the ends of the normal numbers, infinities, NaNs that are quiet, signalling and negative, integers around the limits of the
// conversions, and halves, which show the direction of rounding.
inline constexpr uint32_t kFloats[] = {
    0x00000000, 0x80000000, 0x00000001, 0x80000001, 0x00400000, 0x007FFFFF, 0x807FFFFF, 0x00800000, 0x80800000, 0x7F7FFFFF, 0xFF7FFFFF, 0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC00000,
    0x7FC12345, 0xFFD55555, 0x7F800001, 0xFF812345, 0x3F800000, 0xBF800000, 0x3F000000, 0xBF000000, 0x3FC00000, 0xBFC00000, 0x40200000, 0xC0200000, 0x3F800001, 0x3F7FFFFF, 0x40490FDB,
    0x4EFFFFFF, 0x4F000000, 0xCF000000, 0xCF000001, 0x4F800000, 0x4B000001, 0xCB7FFFFF, 0x4A800001, 0x501502F9, 0xD01502F9, 0x3EAAAAAB, 0x0C800001, 0x1F800003, 0x9F800003, 0x5F123456, 0x20000000,
};
// Lanes of integers: every place where a sign, a carry or a saturation begins.
inline const std::vector<uint64_t>& integers() {
    static const std::vector<uint64_t> all = [] {
        std::vector<uint64_t> v = {0, 1, 15, 16, 31, 32, 63, 64, 0x100000000ull, 0x8000000000000000ull, 0x00FF00FF00FF00FFull, 0x0102030405060708ull, 0xFEDCBA9876543210ull, 0x7F80FF0001FE8001ull};
        for (const uint32_t w : {0x7Fu, 0x80u, 0xFFu, 0x100u, 0x7FFFu, 0x8000u, 0x8001u, 0xFF80u, 0xFF7Fu, 0xFFFFu, 0x7F7Fu, 0x8080u, 0x0101u}) v.push_back(w * 0x0001000100010001ull);
        for (const uint32_t w : {0x7FFFu, 0x8000u, 0xFFFFu, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu, 0xFFFF8000u, 0xFFFF7FFFu}) v.push_back(w * 0x0000000100000001ull);
        return v;
    }();
    return all;
}
inline uint64_t any_integer(Random& r) { return r.below(4) ? r.next() : integers()[r.below(uint32_t(integers().size()))]; }
inline uint32_t any_float(Random& r) {
    const uint64_t v = r.next();
    if ((v & 3) == 0) return kFloats[r.below(uint32_t(std::size(kFloats)))];
    return uint32_t(v >> 32 & 0x807FFFFF) | (87 + r.below(80)) << 23;                          // 2^-40 to 2^39
}
inline X86Xmm any_floats(Random& r) { return words(any_float(r), any_float(r), any_float(r), any_float(r)); }

// Every pair of the floats above, in every lane, and random ones.
struct Operands { std::vector<X86Xmm> d, s; };
inline const Operands& float_operands() {
    static const Operands all = [] {
        Operands o;
        const size_t count = std::size(kFloats);
        for (size_t a = 0; a < count; ++a) {
            for (size_t b = 0; b < count; ++b) {
                o.d.push_back(words(kFloats[a], kFloats[b], kFloats[(a + 1) % count], kFloats[(b + 7) % count]));
                o.s.push_back(words(kFloats[b], kFloats[a], kFloats[(b + 7) % count], kFloats[(a + 3) % count]));
            }
        }
        Random random{3};
        for (int n = 0; n < 20000; ++n) { o.d.push_back(any_floats(random)); o.s.push_back(any_floats(random)); }
        return o;
    }();
    return all;
}

// The nearest float to an exact value has one representation; a NaN that arithmetic makes has several. On x86-64 it is that of the first operand that is one, or
// 0xFFC00000 when none is; which of two is not promised, and arm64 has its own rules.
inline bool same_float(uint32_t got, uint32_t want, uint32_t a, uint32_t b) {
    if (got == want) return true;
    if (!is_nan(got) || !is_nan(want)) return false;
#if X86_SSE_HOST
    return is_nan(a) && is_nan(b) && (got == (a | 0x00400000) || got == (b | 0x00400000));
#else
    (void)a, (void)b;
    return (got & 0x00400000) != 0;
#endif
}

struct Compare {                                                                             // counts what differs and prints the first few
    const char* name;
    int wrong = 0, seen = 0;
    explicit Compare(const char* n) : name(n) {}
    Compare(const Compare&) = delete;
    Compare& operator=(const Compare&) = delete;
    ~Compare() { CHECK_EQ(wrong, 0); CHECK(seen > 0); }

    void operator()(uint64_t d, uint64_t s, uint64_t got, uint64_t want) {
        ++seen;
        if (got == want || ++wrong > 5) return;
        std::printf("  %s %016llx, %016llx: %016llx, expected %016llx\n", name, (unsigned long long)d, (unsigned long long)s, (unsigned long long)got, (unsigned long long)want);
    }
    void operator()(const X86Xmm& d, const X86Xmm& s, const X86Xmm& got, const X86Xmm& want, bool arithmetic = false) {
        ++seen;
        bool same = true;
        for (int n = 0; n < 4; ++n) same = same && (arithmetic ? same_float(got.u[n], want.u[n], d.u[n], s.u[n]) : got.u[n] == want.u[n]);
        if (same || ++wrong > 5) return;
        std::printf("  %s", name);
        for (const X86Xmm* v : {&d, &s, &got, &want}) std::printf("%s%08x %08x %08x %08x", v == &d ? " " : v == &s ? ", " : v == &got ? ": " : ", expected ", unsigned(v->u[0]), unsigned(v->u[1]), unsigned(v->u[2]), unsigned(v->u[3]));
        std::printf("\n");
    }
};

// Rounding fields and flush-to-zero as ldmxcsr takes them.
inline constexpr uint32_t kNearest = 0x1F80, kDown = 0x3F80, kUp = 0x5F80, kToZero = 0x7F80, kFlush = 0x9F80;

// Runs `f` with the host set as MXCSR says. The barriers keep the compiler from moving arithmetic out of it, or from doing it itself: it only knows round to nearest.
template <class F> [[gnu::noinline]] void with_mode(uint32_t mxcsr, F&& f) {
    x86_host_float(mxcsr);
    __asm__ __volatile__("" ::: "memory");
    f();
    __asm__ __volatile__("" ::: "memory");
    x86_host_float(kNearest);
}

}  // namespace simd_test
