// XMA (Xbox 360) frame decoder: one mono or stereo frame of 512 samples at a time, no allocation, no file or hardware knowledge.
//
// XMA is WMA Pro with a fixed profile: frames of 512 samples cut into subframes of 512, 256 or 128, sine windows, one IMDCT per subframe, scale factor
// bands on a Bark-like scale and Huffman coded coefficients. This is our own implementation of that bitstream; the format was learnt by reading
// FFmpeg's decoder (LGPL, no code taken) and the results are compared with it. The numbers in xma_tables.inc come from FFmpeg (see that file).
//
// A frame is decoded in two passes: parse() turns the bits into dequantised spectra, synth() does the transforms and the overlap. A damaged frame therefore
// never reaches the output half decoded: its spectrum is replaced by silence and the overlap fades the previous frame out.
#include "nue/audio_codec.h"

#include "../simd4.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

namespace nuea {
namespace {

#include "xma_tables.inc"

constexpr uint32_t kFrame = NUE_XMA_FRAME_SAMPLES, kHalf = kFrame / 2, kMinSub = NUE_XMA_SUBFRAME_SAMPLES;
constexpr uint32_t kMaxSubs = kFrame / kMinSub, kSizes = 3, kMaxBands = 29, kMaxCh = NUE_XMA_MAX_CHANNELS;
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
    template <class Sym> void build(const Sym* sym, const uint8_t* len, uint32_t n, int bias) {
        std::vector<Code> codes(n);
        uint64_t next = 0;
        for (uint32_t i = 0; i < n; ++i) { codes[i] = {uint32_t(next), len[i], int16_t(int(sym[i]) + bias)}; next += 1ull << (32 - len[i]); }
        t_.clear();
        table(codes, 0, 0, kRoot);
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
    // First level only: for loops that take several fields from one window. false: the code is longer than kRoot bits.
    bool quick(uint64_t w, int& value, int& bits) const { const VlcEntry e = t_[size_t(w >> (64 - kRoot))]; value = e.value; bits = e.bits; return e.bits >= 0; }
private:
    struct Code { uint32_t code; int len; int16_t value; };
    int table(const std::vector<Code>& codes, uint32_t prefix, int depth, int bits) {
        const size_t base = t_.size();
        t_.resize(base + (size_t(1) << bits), VlcEntry{0, 1});
        for (uint32_t i = 0; i < (1u << bits); ++i) {
            const uint32_t lo = prefix | uint32_t(uint64_t(i) << (32 - depth - bits));
            const uint64_t hi = uint64_t(lo) + (1ull << (32 - depth - bits));
            int longest = 0;
            for (const Code& c : codes) {
                const uint64_t end = uint64_t(c.code) + (1ull << (32 - c.len));
                if (c.len - depth <= bits) { if (c.code <= lo && hi <= end) { t_[base + i] = {c.value, int8_t(c.len - depth)}; break; } }
                else if (c.code >= lo && c.code < hi) longest = std::max(longest, c.len - depth - bits);
            }
            if (longest) { const int sub = std::min(longest, kNext); const int at = table(codes, lo, depth + bits, sub); t_[base + i] = {int16_t(at), int8_t(-sub)}; }
        }
        return int(base);
    }
    std::vector<VlcEntry> t_;
};

// ------------------------------------------------------------------------------------------------------------------------- transform

// Stockham radix-4 FFT on split arrays: M = 256, 128 (one radix-2 step at the end) or 64 points, forward (e^-i).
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
    void run(const float* x, float* out) const {
        const uint32_t m = len / 2;
        alignas(16) float a[4][kFrame / 2];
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

// ------------------------------------------------------------------------------------------------------------------------- shared tables

struct Bands {
    uint16_t edge[kSizes][kMaxBands + 1];                          // coefficient index where each band starts; edge[s][count] = subframe length
    uint8_t count[kSizes];
    uint8_t map[kSizes][kSizes][kMaxBands];                        // map[to][from][band]: band of size `from` that covers `band` of size `to`
};

struct Tables {
    Vlc sf, sf_run, coef[2], vec4, vec2, vec1;
    Bands bands[4];                                                // 24000, 32000, 44100, 48000 Hz
    Imdct imdct[kSizes];                                           // 512, 256, 128
    float win[kSizes][2][kHalf];                                   // rising / falling halves of the sine windows of 512, 256, 128 samples
    static constexpr int kGainMin = -400, kGainMax = 600;
    float gain[kGainMax - kGainMin + 1];                           // 10^(n / 20)
    Tables() {
        sf.build(kSfSym, kSfLen, uint32_t(sizeof(kSfLen)), -60);
        sf_run.build(kSfRunSym, kSfRunLen, uint32_t(sizeof(kSfRunLen)), 0);
        coef[0].build(kCoef0Sym, kCoef0Len, uint32_t(sizeof(kCoef0Len)), 0);
        coef[1].build(kCoef1Sym, kCoef1Len, uint32_t(sizeof(kCoef1Len)), 0);
        vec4.build(kVec4Sym, kVec4Len, uint32_t(sizeof(kVec4Len)), -1);
        vec2.build(kVec2Sym, kVec2Len, uint32_t(sizeof(kVec2Len)), -1);
        vec1.build(kVec1Sym, kVec1Len, uint32_t(sizeof(kVec1Len)), 0);
        static const uint32_t rates[4] = {24000, 32000, 44100, 48000};
        for (uint32_t r = 0; r < 4; ++r) {
            Bands& b = bands[r];
            std::memset(&b, 0, sizeof(b));
            for (uint32_t s = 0; s < kSizes; ++s) {
                const uint32_t len = kFrame >> s;
                uint32_t n = 0;
                for (const uint16_t freq : kCriticalFreq) {
                    const uint32_t e = ((len * 2 * freq) / rates[r] + 2) & ~3u;
                    if (e > b.edge[s][n]) b.edge[s][++n] = uint16_t(std::min(e, len));
                    if (e >= len) break;
                }
                b.edge[s][n] = uint16_t(len);
                b.count[s] = uint8_t(n);
            }
            for (uint32_t to = 0; to < kSizes; ++to)
                for (uint32_t k = 0; k < b.count[to]; ++k) {
                    const uint32_t centre = (uint32_t(b.edge[to][k] + b.edge[to][k + 1] - 1) << to) >> 1;
                    for (uint32_t from = 0; from < kSizes; ++from) {
                        uint32_t v = 0;
                        while (v + 1 < b.count[from] && (uint32_t(b.edge[from][v + 1]) << from) < centre) ++v;
                        b.map[to][from][k] = uint8_t(v);
                    }
                }
        }
        for (uint32_t s = 0; s < kSizes; ++s) {
            const uint32_t w = kFrame >> s;
            imdct[s].init(w);
            for (uint32_t i = 0; i < w / 2; ++i) {
                const double a = kPi * (i + 0.5) / (2.0 * w);
                win[s][0][i] = float(std::sin(a)); win[s][1][i] = float(std::cos(a));
            }
        }
        for (int i = kGainMin; i <= kGainMax; ++i) gain[i - kGainMin] = float(std::pow(10.0, i / 20.0));
    }
    float gain_of(int e) const { return gain[std::min(std::max(e, kGainMin), kGainMax) - kGainMin]; }
};

const Tables& tables() { static const Tables t; return t; }

uint32_t rate_index(uint32_t rate) { return rate > 44100 ? 3 : rate > 32000 ? 2 : rate > 24000 ? 1 : 0; }

struct Channel {
    alignas(16) float overlap[kHalf];                              // second half of the last transform, waiting for the next frame
    uint32_t prev_len;                                             // length of the last subframe decoded
    int32_t sf[2][kMaxBands];                                      // scale factors: the last transmitted set and the working set
    uint32_t sf_saved, sf_size, sf_step;                           // which one is saved, for which subframe size, and the step
};

// One frame between the two passes.
struct Work {
    alignas(16) float coef[kMaxCh][kFrame];                        // spectra at the offset of their subframe
    uint32_t subs[kMaxCh];
    uint16_t len[kMaxCh][kMaxSubs];
    bool silent[kMaxCh][kMaxSubs];                                 // no coefficients at all
    uint32_t done[kMaxCh];                                         // subframes parsed so far
    bool have_sf[kMaxCh];                                          // scale factors were transmitted in this frame
};

}  // namespace
}  // namespace nuea

using namespace nuea;

struct nue_xma_decoder_s {
    const Tables* t;
    const Bands* bands;
    uint32_t channels;
    Channel ch[kMaxCh];

    void reset() {
        for (Channel& c : ch) { std::memset(&c, 0, sizeof(c)); c.prev_len = kFrame; c.sf_step = 1; }
    }
    bool layout(Bits& b, Work& w) const;
    bool parse(Bits& b, uint64_t end, Work& w, nue_xma_frame& info);
    bool subframe(Bits& b, uint64_t end, Work& w, const uint32_t* who, uint32_t n, uint32_t offset, uint32_t len);
    const int32_t* scale_factors(Bits& b, Channel& c, uint32_t size, bool first, bool& have) const;
    void coefficients(Bits& b, float* out, uint32_t len, uint32_t vec_count, bool vec_explicit) const;
    void synth(const Work& w, float* out);
    void tail(float* out) const;
};

// How the frame is cut into subframes, for every channel.
bool nue_xma_decoder_s::layout(Bits& b, Work& w) const {
    uint32_t at[kMaxCh] = {};
    for (uint32_t c = 0; c < channels; ++c) w.subs[c] = 0;
    const bool together = b.bit() != 0;
    for (;;) {
        uint32_t cur = kFrame, waiting = 0;
        for (uint32_t c = 0; c < channels; ++c) cur = std::min(cur, at[c]);
        if (cur == kFrame) return true;
        for (uint32_t c = 0; c < channels; ++c) waiting += at[c] == cur;
        const bool last = cur == kFrame - kMinSub;
        bool in[kMaxCh] = {}, any = false;
        for (uint32_t c = 0; c < channels; ++c)
            if (at[c] == cur) { in[c] = together || waiting == 1 || last || b.bit(); any = any || in[c]; }
        uint32_t len = kMinSub;
        if (!last && !b.bit()) len = kFrame;
        else if (!last) len = kFrame >> (1 + b.bit());
        if (!any || cur + len > kFrame) return false;
        for (uint32_t c = 0; c < channels; ++c)
            if (in[c]) { w.len[c][w.subs[c]++] = uint16_t(len); at[c] += len; }
    }
}

static uint32_t escape_value(Bits& b) {
    uint32_t n = 8;
    if (b.bit()) { n = 16; if (b.bit()) { n = 24; if (b.bit()) n = 31; } }
    return b.get(n);
}

void nue_xma_decoder_s::coefficients(Bits& b, float* out, uint32_t len, uint32_t vec_count, bool vec_explicit) const {
    const uint32_t set = b.bit();
    const Vlc& vlc = t->coef[set];
    const uint16_t* run = set ? kCoef1Run : kCoef0Run;
    const uint8_t* level = set ? kCoef1Level : kCoef0Level;
    uint32_t at = 0, zeros = 0;
    bool to_runs = false;
    // Groups of four, until the announced count or, without one, until a stretch of zeros.
    while ((vec_explicit || !to_runs) && at + 3 < vec_count) {
        uint32_t v[4];
        const int s4 = t->vec4.get(b);
        if (s4 >= 0) { v[0] = uint32_t(s4) >> 12; v[1] = (uint32_t(s4) >> 8) & 15; v[2] = (uint32_t(s4) >> 4) & 15; v[3] = uint32_t(s4) & 15; }
        else {
            for (uint32_t i = 0; i < 4; i += 2) {
                const int s2 = t->vec2.get(b);
                if (s2 >= 0) { v[i] = uint32_t(s2) >> 4; v[i + 1] = uint32_t(s2) & 15; continue; }
                for (uint32_t k = i; k < i + 2; ++k) { v[k] = uint32_t(t->vec1.get(b)); if (v[k] == 100) v[k] += escape_value(b); }
            }
        }
        const uint64_t signs = b.window();
        uint32_t used = 0;
        for (uint32_t i = 0; i < 4; ++i) {
            if (v[i]) { const float f = float(v[i]); out[at + i] = ((signs << used++) >> 63) ? f : -f; zeros = 0; }
            else { out[at + i] = 0.0f; to_runs = ++zeros > (len >> 8) || to_runs; }
        }
        b.skip(used);
        at += 4;
    }
    if (at >= len) return;
    std::memset(out + at, 0, (len - at) * sizeof(float));
    const uint32_t run_bits = log2u(len - 1) + 1;
    while (at < len) {
        const uint64_t w = b.window();
        const int code = vlc.get(b, w);
        if (code > 1) {
            at += run[code];
            const float f = float(level[code]);
            if (at < len) out[at] = b.bit() ? f : -f;
            ++at;
        } else if (code == 1) return;                              // nothing but zeros left
        else {
            const float f = float(escape_value(b));
            if (b.bit()) {
                if (b.bit()) { if (b.bit()) return; at += b.get(run_bits) + 4; }
                else at += b.get(2) + 1;
            }
            if (at < len) out[at] = b.bit() ? f : -f;
            ++at;
        }
    }
}

// Reads the scale factors of one channel, or carries the last ones over from another subframe size. `have`: a set was already transmitted in this frame.
const int32_t* nue_xma_decoder_s::scale_factors(Bits& b, Channel& c, uint32_t size, bool first, bool& have) const {
    const uint32_t n = bands->count[size];
    int32_t* work = c.sf[c.sf_saved ^ 1];
    if (have) for (uint32_t i = 0; i < n; ++i) work[i] = c.sf[c.sf_saved][bands->map[size][c.sf_size][i]];
    if (!first && !b.bit()) return work;
    if (!have) {
        c.sf_step = b.get(2) + 1;
        int32_t v = int32_t(45 / c.sf_step);
        for (uint32_t i = 0; i < n; ++i) work[i] = v += t->sf.get(b);
    } else {
        for (uint32_t i = 0; i < n; ++i) {
            const int s = t->sf_run.get(b);
            uint32_t skip, plus;
            int32_t v;
            if (s == 1) break;
            if (s == 0) { const uint32_t e = b.get(14); v = int32_t(e >> 6); plus = e & 1; skip = (e & 0x3f) >> 1; }
            else { skip = kSfRunRun[s]; v = kSfRunLevel[s]; plus = b.bit(); }
            i += skip;
            if (i >= n) return nullptr;
            work[i] += plus ? v : -v;
        }
    }
    c.sf_saved ^= 1; c.sf_size = size;                             // kept for the next subframes
    have = true;
    return work;
}

// One subframe: `who` lists the n channels that share it.
bool nue_xma_decoder_s::subframe(Bits& b, uint64_t end, Work& w, const uint32_t* who, uint32_t n, uint32_t offset, uint32_t len) {
    const uint32_t size = log2u(kFrame / len), band_count = bands->count[size];
    const uint16_t* edge = bands->edge[size];
    if (b.bit()) {                                                 // extension: a counted run of bits to ignore
        uint32_t fill = b.get(2);
        if (fill == 0) { const uint32_t k = b.get(4); fill = b.get(k) + 1; }
        if (b.pos() + fill > end) return false;
        b.skip(fill);
    }
    if (b.bit()) return false;                                     // reserved
    uint64_t joined = 0;                                           // bands coded as difference / sum of the two channels
    bool join = false;
    if (channels > 1) {
        if (b.bit()) return false;
        if (n == 2) {
            if (!b.bit()) {
                join = true;
                if (b.bit()) joined = ~0ull; else for (uint32_t i = 0; i < band_count; ++i) joined |= uint64_t(b.bit()) << i;
            } else if (b.bit()) return false;
        }
    }
    bool coded[kMaxCh] = {}, any = false;
    for (uint32_t i = 0; i < n; ++i) { coded[i] = b.bit() != 0; any = any || coded[i]; }
    if (!any) {
        for (uint32_t i = 0; i < n; ++i) { std::memset(w.coef[who[i]] + offset, 0, len * sizeof(float)); w.silent[who[i]][w.done[who[i]]] = true; }
        return true;
    }
    uint32_t vec_count[kMaxCh];
    const bool vec_explicit = b.bit() != 0;
    for (uint32_t i = 0; i < n; ++i) {
        vec_count[i] = vec_explicit ? b.get(log2u((len + 3) / 4) + 1) << 2 : len;
        if (vec_count[i] > len) return false;
    }
    int32_t step = int32_t(b.get(6) ^ 32) - 32, base = 90 + step;
    if (step == -32 || step == 31) {
        int32_t more = 0, k;
        while ((k = int32_t(b.get(5))) == 31 && b.pos() < end) more += 31;
        base += step == 31 ? more + k : -(more + k);
    }
    int32_t quant[kMaxCh] = {base, base};
    if (n > 1) {
        const uint32_t bits = b.get(3);
        for (uint32_t i = 0; i < n; ++i) if (b.bit()) quant[i] += bits ? int32_t(b.get(bits)) + 1 : 1;
    }
    const int32_t* sf[kMaxCh];
    for (uint32_t i = 0; i < n; ++i) {
        sf[i] = scale_factors(b, ch[who[i]], size, w.done[who[i]] == 0, w.have_sf[who[i]]);
        if (!sf[i]) return false;
    }
    for (uint32_t i = 0; i < n; ++i) {
        float* c = w.coef[who[i]] + offset;
        if (coded[i] && b.pos() < end) coefficients(b, c, len, vec_count[i], vec_explicit);
        else std::memset(c, 0, len * sizeof(float));
        w.silent[who[i]][w.done[who[i]]] = !coded[i] && !join;
    }
    if (b.pos() > end) return false;
    if (join) {
        float *a = w.coef[0] + offset, *d = w.coef[1] + offset;
        for (uint32_t k = 0; k < band_count; ++k) {
            const uint32_t lo = edge[k], hi = edge[k + 1];         // multiples of 4
            if ((joined >> k) & 1) {
                for (uint32_t i = lo; i < hi; i += 4) {
                    const f32x4 x = v_load(a + i), y = v_load(d + i);
                    v_store(a + i, v_sub(x, y)); v_store(d + i, v_add(x, y));
                }
            } else {
                const f32x4 g = v_set1(181.0f / 128.0f);
                for (uint32_t i = lo; i < hi; i += 4) { v_store(a + i, v_mul(v_load(a + i), g)); v_store(d + i, v_mul(v_load(d + i), g)); }
            }
        }
    }
    for (uint32_t i = 0; i < n; ++i) {
        float* c = w.coef[who[i]] + offset;
        const int32_t sf_step = int32_t(ch[who[i]].sf_step), top = *std::max_element(sf[i], sf[i] + band_count);
        for (uint32_t k = 0; k < band_count; ++k) {
            const f32x4 g = v_set1(t->gain_of(quant[i] - (top - sf[i][k]) * sf_step) * (1.0f / 32768.0f));
            for (uint32_t q = edge[k]; q < edge[k + 1]; q += 4) v_store(c + q, v_mul(v_load(c + q), g));
        }
    }
    return true;
}

// Bits to spectra. b stands at the length field of the frame; `end` is the bit after the frame.
bool nue_xma_decoder_s::parse(Bits& b, uint64_t end, Work& w, nue_xma_frame& info) {
    b.skip(NUE_XMA_FRAME_LENGTH_BITS);
    if (!layout(b, w)) return false;
    if (channels > 1 && b.bit() && b.bit()) b.skip(4 * channels * channels);       // post-processing matrix, not used
    b.skip(8);                                                     // dynamic range gain, not applied by the console either
    if (b.bit()) {
        if (b.bit()) info.trim_start = std::min(b.get(10), kFrame);
        if (b.bit()) info.trim_end = std::min(b.get(10), kFrame);
    }
    uint32_t at[kMaxCh] = {};
    for (uint32_t c = 0; c < channels; ++c) { w.done[c] = 0; w.have_sf[c] = false; }
    for (;;) {                                                     // the channel that is furthest behind goes first, with every channel cut the same way there
        uint32_t lead = 0;
        for (uint32_t c = 1; c < channels; ++c) if (at[c] < at[lead]) lead = c;
        const uint32_t offset = at[lead];
        if (offset == kFrame) break;
        const uint32_t len = w.len[lead][w.done[lead]];
        uint32_t who[kMaxCh], n = 0;
        for (uint32_t c = 0; c < channels; ++c) if (at[c] == offset && w.len[c][w.done[c]] == len) who[n++] = c;
        if (!subframe(b, end, w, who, n, offset, len)) return false;
        for (uint32_t i = 0; i < n; ++i) { at[who[i]] += len; ++w.done[who[i]]; }
    }
    return b.pos() + 2 == end;                                     // one spare bit and the "more frames" bit; anything else means the bits were not what they seemed
}

// Spectra to samples: out receives 512 planar samples per channel.
void nue_xma_decoder_s::synth(const Work& w, float* out) {
    for (uint32_t c = 0; c < channels; ++c) {
        Channel& s = ch[c];
        alignas(16) float buf[kFrame + kHalf];                     // [0, 256) overlap of the previous frame, then this frame's transforms
        std::memcpy(buf, s.overlap, sizeof(s.overlap));
        uint32_t offset = 0;
        for (uint32_t i = 0; i < w.subs[c]; ++i) {
            const uint32_t len = w.len[c][i], size = log2u(kFrame / len);
            float* x = buf + kHalf + offset;
            if (w.silent[c][i]) std::memset(x, 0, len * sizeof(float));
            else t->imdct[size].run(w.coef[c] + offset, x);
            const uint32_t span = std::min(s.prev_len, len), half = span / 2, ws = log2u(kFrame / span);      // the shorter neighbour decides the window
            float *lo = x - half, *hi = x + half;
            const float *rise = t->win[ws][0], *fall = t->win[ws][1];
            for (uint32_t k = 0; k < half; k += 4) {
                hi -= 4;
                const f32x4 a = v_load(lo + k), d = v_rev(v_load(hi)), r = v_load(rise + k), f = v_load(fall + k);
                v_store(lo + k, v_msub(v_mul(a, f), d, r));
                v_store(hi, v_rev(v_madd(v_mul(a, r), d, f)));
            }
            s.prev_len = len;
            offset += len;
        }
        if (out) std::memcpy(out + size_t(c) * kFrame, buf, kFrame * sizeof(float));
        std::memcpy(s.overlap, buf + kFrame, sizeof(s.overlap));
    }
}

// What the last transform leaves for the samples after the frame, without a next frame to overlap with. Exact up to half a window before the middle of the
// overlap (192 samples after a short subframe); faded out from there.
void nue_xma_decoder_s::tail(float* out) const {
    for (uint32_t c = 0; c < channels; ++c) {
        const uint32_t half = ch[c].prev_len / 2, flat = kHalf - half;
        const float* fall = t->win[log2u(kFrame / ch[c].prev_len)][1];                     // cos x, x up to pi / 4 at the end; cos 2x gets to zero there
        for (uint32_t i = 0; i < kHalf; ++i) {
            const float f = i < flat ? 1.0f : fall[i - flat];
            out[c * kHalf + i] = ch[c].overlap[i] * (2.0f * f * f - 1.0f);
        }
    }
}

// Planar f32 to interleaved s16, rounded to nearest and saturated. `n` is a multiple of 8, pcm is aligned.
static void to_s16(const float* pcm, uint32_t ch, uint32_t n, int16_t* out) {
#if defined(NUEA_SIMD_SSE2)
    const __m128 k = _mm_set1_ps(32768.0f), top = _mm_set1_ps(32767.0f);
    auto four = [&](const float* p) { return _mm_cvtps_epi32(_mm_min_ps(_mm_mul_ps(_mm_load_ps(p), k), top)); };
    for (uint32_t i = 0; i < n; i += 8) {
        const __m128i a = _mm_packs_epi32(four(pcm + i), four(pcm + i + 4));
        if (ch == 1) { _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), a); continue; }
        const __m128i z = _mm_packs_epi32(four(pcm + n + i), four(pcm + n + i + 4));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 2 * i), _mm_unpacklo_epi16(a, z));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 2 * i + 8), _mm_unpackhi_epi16(a, z));
    }
#elif defined(NUEA_SIMD_NEON) && (defined(__aarch64__) || defined(_M_ARM64))
    auto eight = [](const float* p) {
        return vqmovn_high_s32(vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(vld1q_f32(p), 32768.0f))), vcvtnq_s32_f32(vmulq_n_f32(vld1q_f32(p + 4), 32768.0f)));
    };
    for (uint32_t i = 0; i < n; i += 8) {
        if (ch == 1) { vst1q_s16(out + i, eight(pcm + i)); continue; }
        int16x8x2_t v; v.val[0] = eight(pcm + i); v.val[1] = eight(pcm + n + i);
        vst2q_s16(out + 2 * i, v);
    }
#else
    for (uint32_t c = 0; c < ch; ++c)
        for (uint32_t i = 0; i < n; ++i) {
            const float x = pcm[size_t(c) * n + i] * 32768.0f;
            out[size_t(i) * ch + c] = int16_t(std::lrintf(x < -32768.0f ? -32768.0f : x > 32767.0f ? 32767.0f : x));
        }
#endif
}

extern "C" {

NUE_API void NUE_CALL nue_xma_parse_packet(const void* packet, nue_xma_packet* out) {
    if (!packet || !out) return;
    const uint8_t* p = static_cast<const uint8_t*>(packet);
    const uint32_t h = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
    const uint32_t first = (h >> 11) & 0x7fff;
    out->frame_count = h >> 26;
    out->first_frame_bit = first + NUE_XMA_PACKET_HEADER_BITS < NUE_XMA_PACKET_BYTES * 8 ? first + NUE_XMA_PACKET_HEADER_BITS : 0;
    out->metadata = (h >> 8) & 7;
    out->skip_packets = h & 0xff;
}

NUE_API uint32_t NUE_CALL nue_xma_frame_length(const void* data, size_t size, uint64_t bit) {
    if (!data || bit + NUE_XMA_FRAME_LENGTH_BITS > uint64_t(size) * 8) return 0;
    const uint32_t n = Bits(static_cast<const uint8_t*>(data), size, bit).get(NUE_XMA_FRAME_LENGTH_BITS);
    return n == 0x7fff || n < 32 ? 0 : n;
}

NUE_API nue_result NUE_CALL nue_xma_decoder_create(uint32_t sample_rate, uint32_t channels, nue_xma_decoder* out) {
    if (!out) return NUE_ERR_INVALID_ARGUMENT;
    *out = nullptr;
    if (!sample_rate || channels == 0 || channels > kMaxCh) return NUE_ERR_INVALID_ARGUMENT;
    auto* d = new (std::nothrow) nue_xma_decoder_s();
    if (!d) return NUE_ERR_OUT_OF_MEMORY;
    d->t = &tables();
    nue_xma_decoder_configure(d, sample_rate, channels);
    *out = d;
    return NUE_OK;
}

NUE_API void NUE_CALL nue_xma_decoder_destroy(nue_xma_decoder d) { delete d; }

NUE_API nue_result NUE_CALL nue_xma_decoder_configure(nue_xma_decoder d, uint32_t sample_rate, uint32_t channels) {
    if (!d || !sample_rate || channels == 0 || channels > kMaxCh) return NUE_ERR_INVALID_ARGUMENT;
    d->bands = &d->t->bands[rate_index(sample_rate)];
    d->channels = channels;
    d->reset();
    return NUE_OK;
}

NUE_API void NUE_CALL nue_xma_decoder_reset(nue_xma_decoder d) { if (d) d->reset(); }

NUE_API nue_result NUE_CALL nue_xma_decode_frame_f32(nue_xma_decoder d, const void* data, size_t size, uint64_t bit, float* out_planar, nue_xma_frame* info) {
    if (!d || !data) return NUE_ERR_INVALID_ARGUMENT;
    nue_xma_frame f;
    std::memset(&f, 0, sizeof(f));
    f.length_bits = nue_xma_frame_length(data, size, bit);
    const uint64_t end = bit + f.length_bits;
    if (info) *info = f;
    if (f.length_bits == 0 || end > uint64_t(size) * 8) return NUE_ERR_END_OF_DATA;
    const uint8_t* p = static_cast<const uint8_t*>(data);
    f.more = Bits(p, size, end - 1).bit() ? NUE_TRUE : NUE_FALSE;
    Work w;
    Bits b(p, size, bit);
    const bool ok = d->parse(b, end, w, f);
    if (!ok) {
        f.trim_start = f.trim_end = 0;
        for (uint32_t c = 0; c < d->channels; ++c) { w.subs[c] = 1; w.len[c][0] = uint16_t(kFrame); w.silent[c][0] = true; }
    }
    d->synth(w, out_planar);
    if (info) *info = f;
    return ok ? NUE_OK : NUE_ERR_CORRUPT;
}

NUE_API nue_result NUE_CALL nue_xma_decode_frame_s16(nue_xma_decoder d, const void* data, size_t size, uint64_t bit, int16_t* out_interleaved, nue_xma_frame* info) {
    alignas(16) float pcm[kMaxCh * kFrame];
    const nue_result r = nue_xma_decode_frame_f32(d, data, size, bit, out_interleaved ? pcm : nullptr, info);
    if (!out_interleaved || (r != NUE_OK && r != NUE_ERR_CORRUPT)) return r;
    to_s16(pcm, d->channels, kFrame, out_interleaved);
    return r;
}

NUE_API void NUE_CALL nue_xma_decoder_tail_f32(nue_xma_decoder d, float* out_planar) { if (d && out_planar) d->tail(out_planar); }

NUE_API void NUE_CALL nue_xma_decoder_tail_s16(nue_xma_decoder d, int16_t* out_interleaved) {
    if (!d || !out_interleaved) return;
    alignas(16) float pcm[kMaxCh * kHalf];
    d->tail(pcm);
    to_s16(pcm, d->channels, kHalf, out_interleaved);
}

}  // extern "C"
