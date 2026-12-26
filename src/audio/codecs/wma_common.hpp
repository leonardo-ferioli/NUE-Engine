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

namespace nuea {
namespace {

constexpr double kPi = 3.14159265358979323846;

inline uint32_t log2u(uint32_t v) { uint32_t n = 0; while (v >>= 1) ++n; return n; }

// ------------------------------------------------------------------------------------------------------------------------- bits

class Bits {
public:
    Bits(const uint8_t* p, size_t bytes, uint64_t pos) : p_(p), bytes_(bytes), pos_(pos) {}
    uint64_t pos() const { return pos_; }
    void skip(uint64_t n) { pos_ += n; }
    // The next bits, first one on top; at least 57 are valid. Past the end of the data they read as zero.
    uint64_t window() const {
        const uint64_t at = pos_ >> 3;
        uint64_t v;
        if (at + 8 <= bytes_) {
            std::memcpy(&v, p_ + at, 8);
#if !defined(__BYTE_ORDER__) || __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#if defined(_MSC_VER) && !defined(__clang__)
            v = _byteswap_uint64(v);
#else
            v = __builtin_bswap64(v);
#endif
#endif
        } else {
            v = 0;
            for (uint32_t i = 0; i < 8; ++i) v = (v << 8) | (at + i < bytes_ ? p_[at + i] : 0);
        }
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
    int get(Bits& b, uint64_t w) const {
        int at = 0, bits = kRoot, used = 0;
        for (;;) {
            const VlcEntry e = t_[size_t(at) + size_t((w << used) >> (64 - bits))];
            if (e.bits >= 0) { b.skip(uint32_t(used + e.bits)); return e.value; }
            used += bits; at = e.value; bits = -e.bits;
        }
    }
    int get(Bits& b) const { return get(b, b.window()); }
    // For loops that take several fields from one window: moves the window on and counts the bits.
    int take(uint64_t& w, uint32_t& used) const {
        int at = 0, bits = kRoot;
        for (;;) {
            const VlcEntry e = t_[size_t(at) + size_t(w >> (64 - bits))];
            const int n = e.bits >= 0 ? e.bits : bits;
            w <<= n; used += uint32_t(n);
            if (e.bits >= 0) return e.value;
            at = e.value; bits = -e.bits;
        }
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
struct RunLevel {
    static constexpr int kRoot = 9, kPerWindow = 57 / kRoot;      // lookups that one Bits::window() is good for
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

// Stockham radix-4 FFT on split arrays: M = 64 .. 1024 points, a power of two (with one radix-2 step at the end when it is no power of 4), forward (e^-i).
struct Fft {
    struct Stage { std::vector<float> w[6]; };                     // re, im of w^p, w^2p, w^3p
    uint32_t m = 0;
    std::vector<Stage> stages;
    void init(uint32_t points) {
        m = points;
        for (uint32_t n = points; n >= 4; n /= 4) {
            Stage s;
            for (uint32_t k = 0; k < 3; ++k)
                for (uint32_t p = 0; p < n / 4; ++p) {
                    const double a = -2.0 * kPi * double(p * (k + 1)) / double(n);
                    s.w[2 * k].push_back(float(std::cos(a))); s.w[2 * k + 1].push_back(float(std::sin(a)));
                }
            stages.push_back(std::move(s));
        }
    }
    // Transforms (re, im) using (tr, ti) as the other buffer; returns true when the result is in the second pair.
    bool run(float* re, float* im, float* tr, float* ti) const {
        float *xr = re, *xi = im, *yr = tr, *yi = ti;
        uint32_t n = m, s = 1;
        for (const Stage& st : stages) {
            const uint32_t q4 = n / 4, d = m / 4;                  // the inputs of a butterfly are always m / 4 apart
            const float *w1r = st.w[0].data(), *w1i = st.w[1].data(), *w2r = st.w[2].data(), *w2i = st.w[3].data(), *w3r = st.w[4].data(), *w3i = st.w[5].data();
            f32x4 r[4], i[4];
            auto butterfly = [&](uint32_t at, f32x4 ar, f32x4 ai, f32x4 br, f32x4 bi, f32x4 cr, f32x4 ci) {
                const f32x4 x0r = v_load(xr + at), x0i = v_load(xi + at), x1r = v_load(xr + at + d), x1i = v_load(xi + at + d);
                const f32x4 x2r = v_load(xr + at + 2 * d), x2i = v_load(xi + at + 2 * d), x3r = v_load(xr + at + 3 * d), x3i = v_load(xi + at + 3 * d);
                const f32x4 pr = v_add(x0r, x2r), pi = v_add(x0i, x2i), mr = v_sub(x0r, x2r), mi = v_sub(x0i, x2i);
                const f32x4 qr = v_add(x1r, x3r), qi = v_add(x1i, x3i), er = v_sub(x1r, x3r), ei = v_sub(x1i, x3i);
                r[0] = v_add(pr, qr); i[0] = v_add(pi, qi);
                const f32x4 tr1 = v_add(mr, ei), ti1 = v_sub(mi, er), tr2 = v_sub(pr, qr), ti2 = v_sub(pi, qi), tr3 = v_sub(mr, ei), ti3 = v_add(mi, er);
                r[1] = v_msub(v_mul(tr1, ar), ti1, ai); i[1] = v_madd(v_mul(tr1, ai), ti1, ar);
                r[2] = v_msub(v_mul(tr2, br), ti2, bi); i[2] = v_madd(v_mul(tr2, bi), ti2, br);
                r[3] = v_msub(v_mul(tr3, cr), ti3, ci); i[3] = v_madd(v_mul(tr3, ci), ti3, cr);
            };
            if (s == 1) {
                for (uint32_t p = 0; p < q4; p += 4) {
                    butterfly(p, v_load(w1r + p), v_load(w1i + p), v_load(w2r + p), v_load(w2i + p), v_load(w3r + p), v_load(w3i + p));
                    v_store4(yr + 4 * p, r[0], r[1], r[2], r[3]); v_store4(yi + 4 * p, i[0], i[1], i[2], i[3]);
                }
            } else {
                for (uint32_t p = 0; p < q4; ++p) {
                    const f32x4 ar = v_set1(w1r[p]), ai = v_set1(w1i[p]), br = v_set1(w2r[p]), bi = v_set1(w2i[p]), cr = v_set1(w3r[p]), ci = v_set1(w3i[p]);
                    for (uint32_t q = 0; q < s; q += 4) {
                        butterfly(s * p + q, ar, ai, br, bi, cr, ci);
                        for (uint32_t k = 0; k < 4; ++k) { v_store(yr + s * (4 * p + k) + q, r[k]); v_store(yi + s * (4 * p + k) + q, i[k]); }
                    }
                }
            }
            std::swap(xr, yr); std::swap(xi, yi);
            n /= 4; s *= 4;
        }
        if (n == 2) {
            for (uint32_t q = 0; q < s; q += 4) {
                const f32x4 ar = v_load(xr + q), ai = v_load(xi + q), br = v_load(xr + q + s), bi = v_load(xi + q + s);
                v_store(yr + q, v_add(ar, br)); v_store(yi + q, v_add(ai, bi)); v_store(yr + q + s, v_sub(ar, br)); v_store(yi + q + s, v_sub(ai, bi));
            }
            std::swap(xr, yr);
        }
        return xr == tr;
    }
};

// Half of an inverse MDCT of L coefficients (the other half is its mirror image): out[L-1-t] = 2/L * sum x[j] cos(pi (2j+1)(2t+1) / 4L), a DCT-IV
// computed with a complex FFT of L/2 points.
struct Imdct {
    uint32_t len = 0;
    Fft fft;
    std::vector<float> pre_r, pre_i, post_r, post_i;
    void init(uint32_t l) {
        len = l; fft.init(l / 2);
        for (uint32_t n = 0; n < l / 2; ++n) {
            const double a = -kPi * double(4 * n + 1) / double(4 * l), b = -kPi * double(n) / double(l), g = 2.0 / double(l);
            pre_r.push_back(float(std::cos(a))); pre_i.push_back(float(std::sin(a)));
            post_r.push_back(float(g * std::cos(b))); post_i.push_back(float(g * std::sin(b)));
        }
    }
    static constexpr uint32_t kMaxLen = 2048;
    void run(const float* x, float* out) const {
        const uint32_t m = len / 2;
        alignas(16) float a[4][kMaxLen / 2];
        for (uint32_t n = 0; n < m; n += 4) {
            f32x4 re, im, unused0, unused1;
            v_load2(x + 2 * n, re, unused0);                       // x[2n]
            v_load2(x + len - 8 - 2 * n, unused1, im);             // x[L-1-2n], in reverse
            im = v_rev(im);
            const f32x4 wr = v_load(&pre_r[n]), wi = v_load(&pre_i[n]);
            v_store(a[0] + n, v_msub(v_mul(re, wr), im, wi)); v_store(a[1] + n, v_madd(v_mul(re, wi), im, wr));
        }
        const bool second = fft.run(a[0], a[1], a[2], a[3]);
        const float *zr = second ? a[2] : a[0], *zi = second ? a[3] : a[1];
        for (uint32_t n = 0; n < m; n += 4) {
            const f32x4 re = v_load(zr + n), im = v_load(zi + n), wr = v_load(&post_r[n]), wi = v_load(&post_i[n]);
            const uint32_t r = m - 4 - n;
            const f32x4 re2 = v_load(zr + r), im2 = v_load(zi + r), wr2 = v_load(&post_r[r]), wi2 = v_load(&post_i[r]);
            v_store2(out + 2 * n, v_sub(v_set1(0.0f), v_madd(v_mul(re, wi), im, wr)), v_rev(v_msub(v_mul(re2, wr2), im2, wi2)));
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
