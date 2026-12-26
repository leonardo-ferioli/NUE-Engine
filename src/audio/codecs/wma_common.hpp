// What the two WMA family decoders (xma.cpp: WMA Pro as the Xbox 360 has it, wma.cpp: WMA 1 and 2) share: bit reader, Huffman tables, inverse MDCT, window.
// Own code. Everything is in an unnamed namespace on purpose: each decoder gets its own inlined copy.
#pragma once
#include "../simd4.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

// The hot loops are functions of their own: inlined into one big one they would compete for registers.
#if defined(_MSC_VER) && !defined(__clang__)
#define NUEA_NOINLINE __declspec(noinline)
#define NUEA_UNLIKELY(x) (x)
#else
#define NUEA_NOINLINE __attribute__((noinline))
#define NUEA_UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif

namespace nuea {
namespace {

constexpr double kPi = 3.14159265358979323846;

inline uint32_t log2u(uint32_t v) {
#if defined(_MSC_VER) && !defined(__clang__)
    uint32_t n = 0; while (v >>= 1) ++n; return n;
#else
    return 31u - uint32_t(__builtin_clz(v | 1));
#endif
}

// ------------------------------------------------------------------------------------------------------------------------- bits

class Bits {
public:
    Bits(const uint8_t* p, size_t bytes, uint64_t pos) : p_(p), bytes_(bytes), pos_(pos) {}
    uint64_t pos() const { return pos_; }
    void skip(uint64_t n) { pos_ += n; }
    // The next bits, first one on top; at least 57 are valid. Past the end of the data they read as zero.
    uint64_t window() const {
        const uint64_t at = pos_ >> 3;
        if (NUEA_UNLIKELY(at + 8 > bytes_)) return window_at_end();
        uint64_t v;
        std::memcpy(&v, p_ + at, 8);
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#if defined(_MSC_VER) && !defined(__clang__)
        v = _byteswap_uint64(v);
#else
        v = __builtin_bswap64(v);
#endif
#endif
        return v << (pos_ & 7);
    }
    uint32_t get(uint32_t n) {                                     // 0..32 bits
        if (n == 0) return 0;
        const uint32_t v = uint32_t(window() >> (64 - n));
        pos_ += n;
        return v;
    }
    uint32_t bit() { return get(1); }
private:
    NUEA_NOINLINE uint64_t window_at_end() const {
        uint64_t v = 0;
        for (uint64_t i = pos_ >> 3, n = i + 8; i < n; ++i) v = (v << 8) | (i < bytes_ ? p_[i] : 0);
        return v << (pos_ & 7);
    }
    const uint8_t* p_;
    size_t bytes_;
    uint64_t pos_;
};

// ------------------------------------------------------------------------------------------------------------------------- Huffman

// Multi-level lookup: kRoot bits first, then sub-tables of up to kNext bits. bits > 0: a symbol; bits < 0: value is the start of a table of -bits bits.
struct VlcEntry { int16_t value; int8_t bits; };

class Vlc {
public:
    static constexpr int kRoot = 9, kNext = 7;
    // Codes in canonical order: their values follow from the lengths.
    template <class Sym> void build(const Sym* sym, const uint8_t* len, uint32_t n, int bias) {
        std::vector<Code> codes(n);
        uint64_t next = 0;
        for (uint32_t i = 0; i < n; ++i) { codes[i] = {uint32_t(next), len[i], int16_t(int(sym[i]) + bias)}; next += 1ull << (32 - len[i]); }
        t_.clear();
        table(codes.data(), codes.data() + n, 0, kRoot);
    }
    int get(Bits& b) const {
        uint64_t w = b.window();
        uint32_t used = 0;
        const int v = take(w, used);
        b.skip(used);
        return v;
    }
    // For loops that take several fields from one window: moves the window on and counts the bits.
    int take(uint64_t& w, uint32_t& used) const {
        VlcEntry e = t_[size_t(w >> (64 - kRoot))];
        if (NUEA_UNLIKELY(e.bits < 0)) {
            int bits = kRoot;
            do {
                w <<= bits; used += uint32_t(bits);
                bits = -e.bits;
                e = t_[size_t(e.value) + size_t(w >> (64 - bits))];
            } while (e.bits < 0);
        }
        w <<= e.bits; used += uint32_t(e.bits);
        return e.value;
    }
private:
    struct Code { uint32_t code; int len; int16_t value; };
    // Table for the codes [c, end), which share their first `depth` bits. Bits that are no code decode as symbol 0 of length 1.
    int table(const Code* c, const Code* end, int depth, int bits) {
        const size_t base = t_.size();
        t_.resize(base + (size_t(1) << bits), VlcEntry{0, 1});
        while (c != end) {
            const uint32_t at = (c->code << depth) >> (32 - bits);
            if (c->len - depth <= bits) {
                for (uint32_t i = 0; i < (1u << (bits - (c->len - depth))); ++i) t_[base + at + i] = {c->value, int8_t(c->len - depth)};
                ++c;
                continue;
            }
            const Code* g = c;
            int longest = 0;
            for (; g != end && (g->code << depth) >> (32 - bits) == at; ++g) longest = std::max(longest, g->len);
            const int sub = std::min(longest - depth - bits, kNext), start = table(c, g, depth + bits, sub);
            t_[base + at] = {int16_t(start), int8_t(-sub)};
            c = g;
        }
        return int(base);
    }
    std::vector<VlcEntry> t_;
};

// Run / level codes, the bulk of both formats: a code, then the sign. One lookup takes one or two of them, signs included, when they fit in kRoot bits (99 % of
// the codes do), which leaves nothing in the common path that depends on the data and would have to be predicted. The rest goes through the Vlc.
template <int Root> struct RunLevel {
    static constexpr int kRoot = Root, kPerWindow = 57 / kRoot;      // lookups that one Bits::window() is good for
    // The first level goes to position at + step[0] - 1, the second to at + step[1] - 1, the next position is at + step[1]. A single code is there twice.
    struct Entry { int16_t step[2]; int8_t level[2]; uint8_t bits; };                      // bits 0: not here
    Entry t[1 << kRoot];
    // of(symbol): its run and level, level 0 for the codes that mean something else. The arguments are those of Vlc::build.
    template <class Sym, class Of> void build(const Sym* sym, const uint8_t* len, uint32_t n, Of&& of) {
        std::memset(t, 0, sizeof(t));
        uint64_t next = 0;
        for (uint32_t i = 0; i < n; next += 1ull << (32 - len[i]), ++i) {
            const std::pair<uint32_t, uint32_t> rl = of(uint32_t(sym[i]));
            const uint32_t bits = len[i] + 1u;
            if (rl.second == 0 || rl.second > 127 || bits > uint32_t(kRoot)) continue;
            const uint32_t at = uint32_t(next >> (32 - kRoot)), half = 1u << (uint32_t(kRoot) - bits);
            const int16_t step = int16_t(rl.first + 1);
            for (uint32_t k = 0; k < 2 * half; ++k) { const int8_t l = int8_t(k < half ? -int(rl.second) : int(rl.second)); t[at + k] = {{step, step}, {l, l}, uint8_t(bits)}; }
        }
        Entry one[1 << kRoot];
        std::memcpy(one, t, sizeof(t));
        for (uint32_t i = 0; i < (1u << kRoot); ++i) {
            const Entry a = one[i], b = one[(i << a.bits) & ((1u << kRoot) - 1)];          // zeros come in from the right: only good if the second code ends before them
            if (a.bits && b.bits && a.bits + b.bits <= kRoot) t[i] = {{a.step[0], int16_t(a.step[0] + b.step[0])}, {a.level[0], b.level[0]}, uint8_t(a.bits + b.bits)};
        }
    }
    const Entry& at(uint64_t w) const { return t[w >> (64 - kRoot)]; }
};

// ------------------------------------------------------------------------------------------------------------------------- transform

// Half of an inverse MDCT of L coefficients (the other half is its mirror image): out[L-1-t] = 2/L * sum x[j] cos(pi (2j+1)(2t+1) / 4L), a DCT-IV
// computed with a complex FFT of M = L/2 points (64 .. 1024). The FFT is a Stockham radix-4 on split arrays; its first pass also does the rotation of the input,
// its last one, of radix 4 or 2 without twiddle factors, the rotation of the output, so that M = 64 goes three times over the data.
struct Imdct {
    static constexpr uint32_t kMaxLen = 2048;
    uint32_t len = 0;
    std::vector<float> rot;                                        // sqrt(2/L) e^(-i pi (n + 1/8) / L), four re, four im, ... : both rotations
    std::vector<float> tw;                                         // w^p, w^2p, w^3p of every pass in the order of use: vectors in the first one, numbers in the others
    void init(uint32_t l) {
        len = l;
        const uint32_t m = l / 2;
        for (uint32_t n = 0; n < m; n += 4)
            for (uint32_t part = 0; part < 2; ++part)
                for (uint32_t k = 0; k < 4; ++k) { const double a = -kPi * (n + k + 0.125) / double(l), g = std::sqrt(2.0 / double(l)); rot.push_back(float(g * (part ? std::sin(a) : std::cos(a)))); }
        for (uint32_t n = m; n > 4; n /= 4) {
            const uint32_t lanes = n == m ? 4 : 1;
            for (uint32_t p = n == m ? 0 : 1; p < n / 4; p += lanes)               // p = 0 of the later passes: all of them 1
                for (uint32_t k = 1; k < 4; ++k)
                    for (uint32_t part = 0; part < 2; ++part)
                        for (uint32_t i = 0; i < lanes; ++i) { const double a = -2.0 * kPi * double((p + i) * k) / double(n); tw.push_back(float(part ? std::sin(a) : std::cos(a))); }
        }
    }
    struct Cx { f32x4 r, i; };
    static Cx mul(Cx a, Cx w) { return {v_msub(v_mul(a.r, w.r), a.i, w.i), v_madd(v_mul(a.r, w.i), a.i, w.r)}; }
    static void radix4(Cx* x) {
        const Cx p{v_add(x[0].r, x[2].r), v_add(x[0].i, x[2].i)}, d{v_sub(x[0].r, x[2].r), v_sub(x[0].i, x[2].i)};
        const Cx q{v_add(x[1].r, x[3].r), v_add(x[1].i, x[3].i)}, e{v_sub(x[1].r, x[3].r), v_sub(x[1].i, x[3].i)};
        x[0] = {v_add(p.r, q.r), v_add(p.i, q.i)}; x[1] = {v_add(d.r, e.i), v_sub(d.i, e.r)};
        x[2] = {v_sub(p.r, q.r), v_sub(p.i, q.i)}; x[3] = {v_sub(d.r, e.i), v_add(d.i, e.r)};
    }
    static void radix2(Cx* x) { const Cx a = x[0], b = x[1]; x[0] = {v_add(a.r, b.r), v_add(a.i, b.i)}; x[1] = {v_sub(a.r, b.r), v_sub(a.i, b.i)}; }

    void run(const float* x, float* out) const { if (len == 128) go<128>(x, out); else go<0>(x, out); }
private:
    // L: the length when it is known at compile time (128 is nearly all of XMA), else 0.
    template <uint32_t L> NUEA_NOINLINE void go(const float* x, float* out) const {
        const uint32_t m = (L ? L : len) / 2;
        alignas(16) float buf[4 * (L ? L / 2 : kMaxLen / 2)];
        float *re = buf, *im = buf + m, *tr = buf + 2 * m, *ti = buf + 3 * m;
        const float *w = tw.data(), *r = rot.data();
        Cx v[4];
        for (uint32_t p = 0; p < m / 4; p += 4, w += 24) {
            for (uint32_t k = 0; k < 4; ++k) {
                const uint32_t n = p + k * (m / 4);
                v[k] = mul({v_even(x + 2 * n), v_odd_rev(x + 2 * m - 8 - 2 * n)}, {v_load(r + 2 * n), v_load(r + 2 * n + 4)});    // x[2n], x[len-1-2n]
            }
            radix4(v);
            for (uint32_t k = 1; k < 4; ++k) v[k] = mul(v[k], {v_load(w + 8 * k - 8), v_load(w + 8 * k - 4)});
            v_store4(re + 4 * p, v[0].r, v[1].r, v[2].r, v[3].r); v_store4(im + 4 * p, v[0].i, v[1].i, v[2].i, v[3].i);
        }
        uint32_t s = 4;
        for (; m / s > 4; s *= 4) {
            const uint32_t d = m / 4;                              // the inputs of a butterfly are always this far apart
            for (uint32_t q = 0; q < s; q += 4) {
                for (uint32_t k = 0; k < 4; ++k) v[k] = {v_load(re + q + k * d), v_load(im + q + k * d)};
                radix4(v);
                for (uint32_t k = 0; k < 4; ++k) { v_store(tr + q + k * s, v[k].r); v_store(ti + q + k * s, v[k].i); }
            }
            for (uint32_t at = s; at < d; at += s, w += 6) {
                const Cx w1{v_set1(w[0]), v_set1(w[1])}, w2{v_set1(w[2]), v_set1(w[3])}, w3{v_set1(w[4]), v_set1(w[5])};
                for (uint32_t q = at; q < at + s; q += 4) {
                    for (uint32_t k = 0; k < 4; ++k) v[k] = {v_load(re + q + k * d), v_load(im + q + k * d)};
                    radix4(v);
                    v[1] = mul(v[1], w1); v[2] = mul(v[2], w2); v[3] = mul(v[3], w3);
                    const uint32_t to = 3 * at + q;                // 4 * at + (q - at)
                    for (uint32_t k = 0; k < 4; ++k) { v_store(tr + to + k * s, v[k].r); v_store(ti + to + k * s, v[k].i); }
                }
            }
            std::swap(re, tr); std::swap(im, ti);
        }
        if (m / s == 4) last<4>(re, im, r, out, m); else last<2>(re, im, r, out, m);
    }
    // Output n of the FFT goes to out[2n] and, from the other end, to out[L-1-2n]: the butterflies at both ends are done together.
    template <uint32_t K> static void last(const float* re, const float* im, const float* r, float* out, uint32_t m) {
        const uint32_t s = m / K;
        for (uint32_t q = 0; q < s / 2; q += 4) {
            const uint32_t at[2] = {q, s - 4 - q};
            Cx v[2][K];
            for (uint32_t e = 0; e < 2; ++e) {
                for (uint32_t k = 0; k < K; ++k) v[e][k] = {v_load(re + at[e] + k * s), v_load(im + at[e] + k * s)};
                if constexpr (K == 4) radix4(v[e]); else radix2(v[e]);
                for (uint32_t k = 0; k < K; ++k) { const uint32_t n = at[e] + k * s; v[e][k] = mul(v[e][k], {v_load(r + 2 * n), v_load(r + 2 * n + 4)}); }
            }
            for (uint32_t e = 0; e < 2; ++e)
                for (uint32_t k = 0; k < K; ++k) v_store2(out + 2 * (at[e] + k * s), v_neg(v[e][k].i), v_rev(v[e ^ 1][K - 1 - k].r));
        }
    }
};

// Overlap at a block boundary: x points to the boundary, before it the second half of the last transform, after it the first half of the next one. `half` is
// half the width of the window (the shorter of the two blocks decides it), rise and fall are its first `half` values, from the outer end to the boundary.
inline void overlap(float* x, uint32_t half, const float* rise, const float* fall) {
    float *lo = x - half, *hi = x + half;
    for (uint32_t k = 0; k < half; k += 4) {
        hi -= 4;
        const f32x4 a = v_load(lo + k), d = v_rev(v_load(hi)), r = v_load(rise + k), f = v_load(fall + k);
        v_store(lo + k, v_msub(v_mul(a, f), d, r));
        v_store(hi, v_rev(v_madd(v_mul(a, r), d, f)));
    }
}

}  // namespace
}  // namespace nuea
