// XMA (Xbox 360) frame decoder: one mono or stereo frame of 512 samples at a time, no allocation, no file or hardware knowledge.
//
// XMA is WMA Pro with a fixed profile: frames of 512 samples cut into subframes of 512, 256 or 128, sine windows, one IMDCT per subframe, scale factor
// bands on a Bark-like scale and Huffman coded coefficients. This is our own implementation of that bitstream; the format was learnt by reading
// FFmpeg's decoder (LGPL, no code taken) and the results are compared with it. The numbers in xma_tables.inc come from FFmpeg (see that file).
//
// A frame is decoded in two passes: parse() turns the bits into dequantised spectra, synth() does the transforms and the overlap. A damaged frame therefore
// never reaches the output half decoded: its spectrum is replaced by silence and the overlap fades the previous frame out.
#include "nue/audio_codec.h"

#include "wma_common.hpp"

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
inline uint32_t size_of(uint32_t len) { return log2u(kFrame) - log2u(len); }           // 0, 1, 2: 512, 256, 128 samples
constexpr uint32_t kMaxSubs = kFrame / kMinSub, kSizes = 3, kMaxBands = 29, kMaxCh = NUE_XMA_MAX_CHANNELS;

// ------------------------------------------------------------------------------------------------------------------------- shared tables

struct Bands {
    uint16_t edge[kSizes][kMaxBands + 1];                          // coefficient index where each band starts; edge[s][count] = subframe length
    uint8_t count[kSizes];
    uint8_t map[kSizes][kSizes][kMaxBands];                        // map[to][from][band]: band of size `from` that covers `band` of size `to`
};

struct Tables {
    Vlc sf, sf_run, coef[2], vec4, vec2, vec1;
    using Quick = RunLevel<9>;
    Quick quick[2];                                                // the short ones of coef
    Bands bands[4];                                                // 24000, 32000, 44100, 48000 Hz
    const WmaTransform* transform[kSizes];                         // 512, 256, 128
    static constexpr int kGainMin = -400, kGainMax = 600;
    float gain[kGainMax - kGainMin + 1];                           // 10^(n / 20) / 32768
    Tables() {
        sf.build(kSfSym, kSfLen, uint32_t(sizeof(kSfLen)), -60);
        sf_run.build(kSfRunSym, kSfRunLen, uint32_t(sizeof(kSfRunLen)), 0);
        coef[0].build(kCoef0Sym, kCoef0Len, uint32_t(sizeof(kCoef0Len)), 0);
        coef[1].build(kCoef1Sym, kCoef1Len, uint32_t(sizeof(kCoef1Len)), 0);
        quick[0].build(kCoef0Sym, kCoef0Len, uint32_t(sizeof(kCoef0Len)), [](uint32_t s) { return std::make_pair(uint32_t(kCoef0Run[s]), uint32_t(kCoef0Level[s])); });
        quick[1].build(kCoef1Sym, kCoef1Len, uint32_t(sizeof(kCoef1Len)), [](uint32_t s) { return std::make_pair(uint32_t(kCoef1Run[s]), uint32_t(kCoef1Level[s])); });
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
        for (uint32_t s = 0; s < kSizes; ++s) transform[s] = &wma_transform(kFrame >> s);
        for (int i = kGainMin; i <= kGainMax; ++i) gain[i - kGainMin] = float(std::pow(10.0, i / 20.0)) * (1.0f / 32768.0f);
    }
    float gain_of(int e) const { return gain[std::min(std::max(e, kGainMin), kGainMax) - kGainMin]; }
};

const Tables& tables() { static const Tables t; return t; }

uint32_t rate_index(uint32_t rate) { return rate > 44100 ? 3 : rate > 32000 ? 2 : rate > 24000 ? 1 : 0; }

struct Channel {
    alignas(16) float overlap[kHalf];                              // second half of the last transform, waiting for the next frame
    uint32_t prev_len;                                             // length of the last subframe decoded
    int32_t sf[2][kMaxBands];                                      // scale factors: the last transmitted set and the working set
    int32_t sf_top;                                                // the largest of the saved set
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
    bool parse(Bits b, uint64_t end, Work& w, nue_xma_frame& info);
    bool subframe(Bits& b, uint64_t end, Work& w, const uint32_t* who, uint32_t n, uint32_t offset, uint32_t len);
    const int32_t* scale_factors(Bits& b, Channel& c, uint32_t size, bool first, bool& have, int32_t& top) const;
    NUEA_NOINLINE Bits coefficients(Bits b, float* out, uint32_t len, uint32_t vec_count, bool vec_explicit) const;
    NUEA_NOINLINE Bits runs(Bits b, float* out, uint32_t at, uint32_t len, uint32_t set) const;
    void synth(const Work& w, uint32_t c, float* buf);
    nue_result decode(const uint8_t* p, size_t size, uint64_t bit, Work& w, nue_xma_frame* info);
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

static float with_sign(float f, uint32_t negative) {
    uint32_t u;
    std::memcpy(&u, &f, 4); u ^= negative << 31; std::memcpy(&f, &u, 4);
    return f;
}

static uint32_t escape_value(Bits& b) {
    uint32_t n = 8;
    if (b.bit()) { n = 16; if (b.bit()) { n = 24; if (b.bit()) n = 31; } }
    return b.get(n);
}

Bits nue_xma_decoder_s::coefficients(Bits b, float* out, uint32_t len, uint32_t vec_count, bool vec_explicit) const {
    const uint32_t set = b.bit();
    uint32_t at = 0, zeros = 0;
    bool to_runs = false;
    // Groups of four, until the announced count or, without one, until a stretch of zeros.
    while ((vec_explicit || !to_runs) && at + 3 < vec_count) {
        uint32_t v[4], used = 0;
        uint64_t w = b.window();                                   // enough for the codes of four values and their signs, as long as none is on its own
        const int s4 = t->vec4.take(w, used);
        if (s4 >= 0) { v[0] = uint32_t(s4) >> 12; v[1] = (uint32_t(s4) >> 8) & 15; v[2] = (uint32_t(s4) >> 4) & 15; v[3] = uint32_t(s4) & 15; }
        else {
            for (uint32_t i = 0; i < 4; i += 2) {
                const int s2 = t->vec2.take(w, used);
                if (s2 >= 0) { v[i] = uint32_t(s2) >> 4; v[i + 1] = uint32_t(s2) & 15; continue; }
                v[i] = uint32_t(t->vec1.take(w, used));                        // up to 1 + 12 + 12 + 11 bits so far
                if (v[i] == 100) { b.skip(used); v[i] += escape_value(b); used = 0; w = b.window(); }
                v[i + 1] = uint32_t(t->vec1.take(w, used));
                b.skip(used);
                if (v[i + 1] == 100) v[i + 1] += escape_value(b);
                used = 0; w = b.window();
            }
        }
        // One bit for every value that is not 0; no branches: they would be guesses.
        const uint32_t s0 = v[0] != 0, s1 = s0 + (v[1] != 0), s2 = s1 + (v[2] != 0), s3 = s2 + (v[3] != 0), neg = uint32_t(~w >> 60);     // bit 3: the first one
        out[at] = with_sign(float(int32_t(v[0])), s0 & (neg >> 3));
        out[at + 1] = with_sign(float(int32_t(v[1])), (s1 - s0) & (neg >> (3 - s0)));
        out[at + 2] = with_sign(float(int32_t(v[2])), (s2 - s1) & (neg >> (3 - s1)));
        out[at + 3] = with_sign(float(int32_t(v[3])), (s3 - s2) & (neg >> (3 - s2)));
        used += s3;
        for (uint32_t i = 0; i < 4; ++i) {
            zeros = v[i] ? 0 : zeros + 1;
            to_runs |= zeros > (len >> 8);
        }
        b.skip(used);
        at += 4;
    }
    if (at >= len) return b;
    std::memset(out + at, 0, (len - at) * sizeof(float));
    return runs(b, out, at, len, set);
}

// The rest of a subframe as pairs of a run of zeros and a level.
Bits nue_xma_decoder_s::runs(Bits b, float* out, uint32_t at, uint32_t len, uint32_t set) const {
    const Tables::Quick& quick = t->quick[set];
    const uint32_t run_bits = log2u(len - 1) + 1;
    while (at < len) {
        uint64_t w = b.window();
        uint32_t used = 0;
        for (int k = 0; k < Tables::Quick::kPerWindow; ++k) {
            const Tables::Quick::Entry e = quick.at(w);
            const uint32_t next = at + uint32_t(e.step[1]);
            if (e.bits == 0 || next > len) goto other;
            out[at + uint32_t(e.step[0]) - 1] = float(e.level[0]);
            out[next - 1] = float(e.level[1]);
            at = next; used += e.bits; w <<= e.bits;
            if (at == len) { b.skip(used); return b; }
        }
        b.skip(used);
        continue;
    other:
        b.skip(used);
        const int code = t->coef[set].get(b);
        if (code == 1) return b;                                   // nothing but zeros left
        float f;
        if (code > 1) { at += (set ? kCoef1Run : kCoef0Run)[code]; f = float((set ? kCoef1Level : kCoef0Level)[code]); }
        else {
            f = float(escape_value(b));
            if (b.bit()) {
                if (b.bit()) { if (b.bit()) return b; at += b.get(run_bits) + 4; }
                else at += b.get(2) + 1;
            }
        }
        if (at < len) out[at] = with_sign(f, b.bit() ^ 1);
        ++at;
    }
    return b;
}

// Reads the scale factors of one channel, or carries the last ones over from another subframe size. `have`: a set was already transmitted in this frame.
const int32_t* nue_xma_decoder_s::scale_factors(Bits& b, Channel& c, uint32_t size, bool first, bool& have, int32_t& top) const {
    const uint32_t n = bands->count[size];
    int32_t* work = c.sf[c.sf_saved ^ 1];
    if (have && size == c.sf_size) {                               // the usual case: the ones of the last subframe as they are, or changes to them
        if (!first && !b.bit()) { top = c.sf_top; return c.sf[c.sf_saved]; }
        std::memcpy(work, c.sf[c.sf_saved], sizeof(c.sf[0]));
    } else {
        if (have) for (uint32_t i = 0; i < n; ++i) work[i] = c.sf[c.sf_saved][bands->map[size][c.sf_size][i]];
        if (!first && !b.bit()) { top = *std::max_element(work, work + n); return work; }
    }
    if (!have) {
        c.sf_step = b.get(2) + 1;
        int32_t v = int32_t(45 / c.sf_step);
        for (uint32_t i = 0; i < n;) {
            uint64_t w = b.window();
            uint32_t used = 0;
            for (const uint32_t stop = std::min(i + 3, n); i < stop; ++i) work[i] = v += t->sf.take(w, used);              // up to 19 bits each
            b.skip(used);
        }
    } else {
        uint64_t w = b.window();
        uint32_t used = 0;
        for (uint32_t i = 0; i < n; ++i) {
            if (used > 57 - 35) { b.skip(used); used = 0; w = b.window(); }        // up to 21 bits of code and 14 more
            const int s = t->sf_run.take(w, used);
            if (s == 1) break;
            uint32_t skip, plus, bits;
            int32_t v;
            if (s == 0) { const uint32_t e = uint32_t(w >> 50); v = int32_t(e >> 6); plus = e & 1; skip = (e & 0x3f) >> 1; bits = 14; }
            else { skip = kSfRunRun[s]; v = kSfRunLevel[s]; plus = uint32_t(w >> 63); bits = 1; }
            w <<= bits; used += bits;
            i += skip;
            if (i >= n) return nullptr;
            work[i] += plus ? v : -v;
        }
        b.skip(used);
    }
    c.sf_saved ^= 1; c.sf_size = size;                             // kept for the next subframes
    have = true;
    c.sf_top = top = *std::max_element(work, work + n);
    return work;
}

// One subframe: `who` lists the n channels that share it.
bool nue_xma_decoder_s::subframe(Bits& b, uint64_t end, Work& w, const uint32_t* who, uint32_t n, uint32_t offset, uint32_t len) {
    const uint32_t size = size_of(len), band_count = bands->count[size];
    const uint16_t* edge = bands->edge[size];
    if (b.bit()) {                                                 // extension: a counted run of bits to ignore
        uint32_t fill = b.get(2);
        if (fill == 0) { const uint32_t k = b.get(4); fill = b.get(k) + 1; }
        if (b.pos() + fill > end) return false;
        b.skip(fill);
    }
    if (b.bit()) return false;                                     // reserved
    uint32_t joined = 0;                                           // bands coded as difference / sum of the two channels, the first one on top
    bool join = false;
    if (channels > 1) {
        if (b.bit()) return false;
        if (n == 2) {
            if (!b.bit()) {
                join = true;
                joined = b.bit() ? ~0u : b.get(band_count) << (32 - band_count);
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
    int32_t top[kMaxCh];
    for (uint32_t i = 0; i < n; ++i) {
        sf[i] = scale_factors(b, ch[who[i]], size, w.done[who[i]] == 0, w.have_sf[who[i]], top[i]);
        if (!sf[i]) return false;
    }
    for (uint32_t i = 0; i < n; ++i) {
        float* c = w.coef[who[i]] + offset;
        if (coded[i] && b.pos() < end) b = coefficients(b, c, len, vec_count[i], vec_explicit);
        else std::memset(c, 0, len * sizeof(float));
        w.silent[who[i]][w.done[who[i]]] = !coded[i] && !join;
    }
    if (b.pos() > end) return false;
    if (join) {
        float *a = w.coef[0] + offset, *d = w.coef[1] + offset;
        for (uint32_t k = 0; k < band_count; ++k) {
            const uint32_t lo = edge[k], hi = edge[k + 1];         // multiples of 4
            if ((joined << k) >> 31) {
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
        const int32_t sf_step = int32_t(ch[who[i]].sf_step);
        for (uint32_t k = 0; k < band_count; ++k) {
            const f32x4 g = v_set1(t->gain_of(quant[i] - (top[i] - sf[i][k]) * sf_step));
            for (uint32_t q = edge[k]; q < edge[k + 1]; q += 4) v_store(c + q, v_mul(v_load(c + q), g));
        }
    }
    return true;
}

// Bits to spectra. b stands at the length field of the frame; `end` is the bit after the frame.
bool nue_xma_decoder_s::parse(Bits b, uint64_t end, Work& w, nue_xma_frame& info) {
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

// The frame at `bit`: its spectra, or silence if it is damaged.
nue_result nue_xma_decoder_s::decode(const uint8_t* p, size_t size, uint64_t bit, Work& w, nue_xma_frame* info) {
    nue_xma_frame f;
    std::memset(&f, 0, sizeof(f));
    f.length_bits = nue_xma_frame_length(p, size, bit);
    const uint64_t end = bit + f.length_bits;
    if (info) *info = f;
    if (f.length_bits == 0 || end > uint64_t(size) * 8) return NUE_ERR_END_OF_DATA;
    f.more = Bits(p, size, end - 1).bit() ? NUE_TRUE : NUE_FALSE;
    const bool ok = parse(Bits(p, size, bit), end, w, f);
    if (!ok) {
        f.trim_start = f.trim_end = 0;
        for (uint32_t c = 0; c < channels; ++c) { w.subs[c] = 1; w.len[c][0] = uint16_t(kFrame); w.silent[c][0] = true; }
    }
    if (info) *info = f;
    return ok ? NUE_OK : NUE_ERR_CORRUPT;
}

// Spectra of one channel to samples: the first 512 of buf, which has room for kSynth.
constexpr uint32_t kSynth = kFrame + kHalf;                        // the overlap of the previous frame goes to [0, 256), then come this frame's transforms
void nue_xma_decoder_s::synth(const Work& w, uint32_t c, float* buf) {
    Channel& s = ch[c];
    std::memcpy(buf, s.overlap, sizeof(s.overlap));
    uint32_t offset = 0;
    for (uint32_t i = 0; i < w.subs[c]; ++i) {
        const uint32_t len = w.len[c][i], size = size_of(len);
        float* x = buf + kHalf + offset;
        if (w.silent[c][i]) std::memset(x, 0, len * sizeof(float));
        else Imdct::run(*t->transform[size], w.coef[c] + offset, x);
        const uint32_t span = std::min(s.prev_len, len), half = span / 2, ws = size_of(span);      // the shorter neighbour decides the window
        overlap(x, half, t->transform[ws]->rise.data(), t->transform[ws]->fall.data());
        s.prev_len = len;
        offset += len;
    }
    std::memcpy(s.overlap, buf + kFrame, sizeof(s.overlap));
}

// What the last transform leaves for the samples after the frame, without a next frame to overlap with. Exact up to half a window before the middle of the
// overlap (192 samples after a short subframe); faded out from there.
void nue_xma_decoder_s::tail(float* out) const {
    for (uint32_t c = 0; c < channels; ++c) {
        const uint32_t half = ch[c].prev_len / 2, flat = kHalf - half;
        const float* fall = t->transform[log2u(kFrame / ch[c].prev_len)]->fall.data();                     // cos x, x up to pi / 4 at the end; cos 2x gets to zero there
        for (uint32_t i = 0; i < kHalf; ++i) {
            const float f = i < flat ? 1.0f : fall[i - flat];
            out[c * kHalf + i] = ch[c].overlap[i] * (2.0f * f * f - 1.0f);
        }
    }
}

// Planar f32, the channels `stride` apart, to interleaved s16, rounded to nearest and saturated. `n` and `stride` are multiples of 8, pcm is aligned.
static void to_s16(const float* pcm, uint32_t ch, uint32_t n, uint32_t stride, int16_t* out) {
#if defined(NUEA_SIMD_SSE2)
    const __m128 k = _mm_set1_ps(32768.0f), top = _mm_set1_ps(32767.0f);
    auto four = [&](const float* p) { return _mm_cvtps_epi32(_mm_min_ps(_mm_mul_ps(_mm_load_ps(p), k), top)); };
    for (uint32_t i = 0; i < n; i += 8) {
        const __m128i a = _mm_packs_epi32(four(pcm + i), four(pcm + i + 4));
        if (ch == 1) { _mm_storeu_si128(reinterpret_cast<__m128i*>(out + i), a); continue; }
        const __m128i z = _mm_packs_epi32(four(pcm + stride + i), four(pcm + stride + i + 4));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 2 * i), _mm_unpacklo_epi16(a, z));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(out + 2 * i + 8), _mm_unpackhi_epi16(a, z));
    }
#elif defined(NUEA_SIMD_NEON) && (defined(__aarch64__) || defined(_M_ARM64))
    auto eight = [](const float* p) {
        return vqmovn_high_s32(vqmovn_s32(vcvtnq_s32_f32(vmulq_n_f32(vld1q_f32(p), 32768.0f))), vcvtnq_s32_f32(vmulq_n_f32(vld1q_f32(p + 4), 32768.0f)));
    };
    for (uint32_t i = 0; i < n; i += 8) {
        if (ch == 1) { vst1q_s16(out + i, eight(pcm + i)); continue; }
        int16x8x2_t v; v.val[0] = eight(pcm + i); v.val[1] = eight(pcm + stride + i);
        vst2q_s16(out + 2 * i, v);
    }
#else
    for (uint32_t c = 0; c < ch; ++c)
        for (uint32_t i = 0; i < n; ++i) {
            const float x = pcm[size_t(c) * stride + i] * 32768.0f;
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
    Work w;
    const nue_result r = d->decode(static_cast<const uint8_t*>(data), size, bit, w, info);
    if (r != NUE_OK && r != NUE_ERR_CORRUPT) return r;
    for (uint32_t c = 0; c < d->channels; ++c) {
        alignas(16) float buf[kSynth];
        d->synth(w, c, buf);
        if (out_planar) std::memcpy(out_planar + size_t(c) * kFrame, buf, kFrame * sizeof(float));
    }
    return r;
}

NUE_API nue_result NUE_CALL nue_xma_decode_frame_s16(nue_xma_decoder d, const void* data, size_t size, uint64_t bit, int16_t* out_interleaved, nue_xma_frame* info) {
    if (!d || !data) return NUE_ERR_INVALID_ARGUMENT;
    Work w;
    const nue_result r = d->decode(static_cast<const uint8_t*>(data), size, bit, w, info);
    if (r != NUE_OK && r != NUE_ERR_CORRUPT) return r;
    alignas(16) float buf[kMaxCh][kSynth];
    for (uint32_t c = 0; c < d->channels; ++c) d->synth(w, c, buf[c]);
    if (out_interleaved) to_s16(buf[0], d->channels, kFrame, kSynth, out_interleaved);
    return r;
}

NUE_API void NUE_CALL nue_xma_decoder_tail_f32(nue_xma_decoder d, float* out_planar) { if (d && out_planar) d->tail(out_planar); }

NUE_API void NUE_CALL nue_xma_decoder_tail_s16(nue_xma_decoder d, int16_t* out_interleaved) {
    if (!d || !out_interleaved) return;
    alignas(16) float pcm[kMaxCh * kHalf];
    d->tail(pcm);
    to_s16(pcm, d->channels, kHalf, kHalf, out_interleaved);
}

}  // extern "C"
