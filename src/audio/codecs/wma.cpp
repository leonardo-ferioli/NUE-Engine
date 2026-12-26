// WMA 1 / WMA 2 frame decoder. The older relative of WMA Pro: frames of 512 to 2048 samples cut into blocks of at least 128, sine windows, spectral envelope
// ("exponents") per band as Huffman coded steps or as line spectral pairs, run / level coded coefficients, and noise in place of high bands at low bit rates.
// Our own implementation; the format was learnt by reading FFmpeg's decoder (LGPL, no code taken) and the results are compared with it. The numbers in
// wma_tables.inc come from FFmpeg (see that file).
//
// As in xma.cpp a frame is decoded in two passes, bits to spectra and spectra to samples, so that a damaged frame is silence and never half a frame.
#include "wma.hpp"

#include "wma_common.hpp"

#include <new>

namespace nuea {
namespace {

#include "wma_tables.inc"

constexpr uint32_t kMaxFrame = WmaDecoder::kMaxFrame, kMaxCh = WmaDecoder::kMaxChannels, kMinBlock = 128, kSizes = 5, kMaxBands = 25;
constexpr uint32_t kMaxBlocks = kMaxFrame / kMinBlock, kNoise = 8192, kReservoir = 32768, kLspCount = 10;
constexpr int kExpMin = -60, kExpMax = 95;

// Coefficient codes: symbol to run and level.
struct CoefCode {
    struct Pair { uint16_t level, run; };
    Vlc vlc;
    using Quick = RunLevel<10>;
    Quick quick;                                                   // the short ones
    std::vector<Pair> pairs;
    void build(const uint16_t* sym, const uint8_t* len, uint32_t n, const uint16_t* runs, uint32_t levels) {
        vlc.build(sym, len, n, 0);
        pairs.assign(2, Pair{0, 0});                               // escape, end of block
        for (uint32_t l = 0; l < levels; ++l)
            for (uint32_t r = 0; r < runs[l]; ++r) pairs.push_back({uint16_t(l + 1), uint16_t(r)});
        quick.build(sym, len, n, [&](uint32_t s) { return std::make_pair(uint32_t(pairs[s].run), uint32_t(pairs[s].level)); });
    }
};

// Everything below is made when the first stream that needs it is opened.
struct Tables {
    Vlc exponent, gain;
    float exp10_16[kExpMax - kExpMin + 1];                         // 10^(n / 16)
    Tables() {
        exponent.build(kWmaExpSym, kWmaExpLen, uint32_t(sizeof(kWmaExpLen)), -60);
        gain.build(kWmaGainSym, kWmaGainLen, uint32_t(sizeof(kWmaGainLen)), -18);
        for (int i = kExpMin; i <= kExpMax; ++i) exp10_16[i - kExpMin] = float(std::pow(10.0, i / 16.0));
    }
};
const Tables& tables() { static const Tables t; return t; }

// The codes of a stream: for the left channel or mid, for the right one or side.
struct CoefPair { CoefCode code[2]; };
const CoefPair& coef_pair(uint32_t set) {
#define NUEA_COEF(p, c, i) p.code[c].build(kWmaCoefSym##i, kWmaCoefLen##i, uint32_t(sizeof(kWmaCoefLen##i)), kWmaRuns##i, uint32_t(sizeof(kWmaRuns##i) / sizeof(kWmaRuns##i[0])))
    switch (set) {
    case 0: { static const CoefPair t = [] { CoefPair p; NUEA_COEF(p, 0, 0); NUEA_COEF(p, 1, 1); return p; }(); return t; }
    case 1: { static const CoefPair t = [] { CoefPair p; NUEA_COEF(p, 0, 2); NUEA_COEF(p, 1, 3); return p; }(); return t; }
    default: { static const CoefPair t = [] { CoefPair p; NUEA_COEF(p, 0, 4); NUEA_COEF(p, 1, 5); return p; }(); return t; }
    }
#undef NUEA_COEF
}

// kNoise numbers, uniform, power 1.
const float* noise_table() {
    static const std::vector<float> t = [] {
        std::vector<float> v(kNoise);
        uint32_t seed = 1;
        for (float& x : v) { seed = seed * 314159u + 1u; x = float(double(int32_t(seed)) * std::sqrt(3.0) / 2147483648.0); }
        return v;
    }();
    return t.data();
}

// What depends on the block size: s = 0 is a whole frame, every step halves it.
struct Layout {
    uint32_t len, bands, coef_end, high_start, high_bands;
    uint16_t band[kMaxBands + 1], high[kMaxBands + 1];             // edges; high: of the bands that may be noise, high[0] = high_start
};

struct Channel {
    alignas(16) float overlap[kMaxFrame / 2];                      // second half of the last transform, waiting for the next frame
    alignas(16) float exponent[kMaxFrame];                         // the envelope as last transmitted, one value per coefficient ...
    float band[kMaxBands];                                         // ... or, with Huffman codes, one per band
    bool stretched;                                                // band[] has been written out to exponent[]
    float exponent_max;
    uint32_t exponent_size;                                        // block size it was sent for
    bool have_exponents;
    uint32_t prev_len;                                             // last block decoded
};

// One frame between the two passes.
struct Work {
    alignas(16) float coef[kMaxCh][kMaxFrame];
    uint32_t blocks;
    uint8_t size[kMaxBlocks];
    bool silent[kMaxCh][kMaxBlocks];
};

class Decoder final : public WmaDecoder {
public:
    explicit Decoder(const WmaFormat& f);
    uint32_t frame_samples() const override { return frame_; }
    uint32_t frames_in(const uint8_t* block, bool first) const override {
        if (!(f_.flags & 2)) return 1;
        const uint32_t n = block[0] & 15u;
        return n && first ? n - 1 : n;
    }
    bool can_start_anywhere() const override { return (f_.flags & 2) || !(f_.flags & 4); }
    void reset(uint64_t frame) override;
    uint32_t begin(const uint8_t* block, bool first) override;
    bool frame(float* out) override;
    void silence(float* out) override { skip_noise(noise_at_); clear(); synth(out); }
    void tail(float* out) override;

private:
    bool parse(Bits& b, uint64_t end);
    bool parse_block(Bits& b, uint64_t end, uint32_t index, uint32_t at, uint32_t s);
    bool block_size(Bits& b, uint32_t& s) const { s = b.get(size_bits_); return s < sizes_; }
    bool exponents_huffman(Bits& b, Channel& c, uint32_t s) const;
    void exponents_lsp(Bits& b, Channel& c, uint32_t s) const;
    void stretch(Channel& c) const;
    NUEA_NOINLINE bool coefficients(Bits& bits, const CoefCode& code, float* out, uint32_t count, uint32_t level_bits) const;
    void skip_noise(uint32_t from) { noise_at_ = (from + frame_ * f_.channels) & (kNoise - 1); }      // as if a whole frame had used it
    void clear() { w_.blocks = 1; w_.size[0] = 0; for (auto& s : w_.silent) s[0] = true; }
    void synth(float* out);
    void keep_rest();

    WmaFormat f_;
    const Tables& t_;
    uint32_t frame_ = 0, frame_bits_ = 0;
    uint32_t sizes_ = 1, size_bits_ = 0, offset_bits_ = 0, coef_start_ = 0;
    bool noise_ = false;
    float noise_level_ = 0;
    const CoefCode* code_[2];
    Layout layout_[kSizes];
    const WmaTransform* transform_[kSizes] = {};                   // by block size as in layout_
    const float* noise_table_ = nullptr;
    std::vector<float> lsp_cos_;

    Channel ch_[kMaxCh];
    Work w_;
    alignas(16) float env_[kMaxFrame];                             // envelope stretched to the block size in use
    uint32_t noise_at_ = 0;
    uint32_t next_ = 0;                                            // size of the next block, announced by the one before it
    bool sizes_known_ = false;

    const uint8_t* block_ = nullptr;                               // the block in progress
    uint64_t pos_ = 0;
    uint32_t left_ = 0;
    bool straddles_ = false, bad_ = false;
    std::vector<uint8_t> rest_;                                    // bit reservoir: the frame that crosses into the next block
    uint32_t rest_bytes_ = 0, rest_start_ = 0;                     // whole bytes held, first bit of the frame
    uint64_t rest_end_ = 0;
    bool rest_ok_ = false, counts_ = false;
    int32_t last_index_ = -1;
};

Decoder::Decoder(const WmaFormat& f) : f_(f), t_(tables()) {
    const uint32_t rate = f.sample_rate;
    frame_bits_ = rate <= 16000 ? 9 : rate <= 22050 || (rate <= 32000 && f.version == 1) ? 10 : 11;
    frame_ = 1u << frame_bits_;
    if (f.flags & 4) {
        const uint32_t steps = ((f.flags >> 3) & 3) + 1 + (f.bytes_per_second * 8 / f.channels >= 32000 ? 2 : 0);
        sizes_ = std::min(steps, frame_bits_ - 7) + 1;
        size_bits_ = log2u(sizes_ - 1) + 1;
    }
    coef_start_ = f.version == 1 ? 3 : 0;

    // Bits per sample decide the code tables, and whether and from which frequency on noise replaces coefficients. Single precision as in the reference, for the
    // same decisions at the limits.
    const float bps = float(f.bytes_per_second * 8) / float(f.channels * rate), bps1 = f.channels == 2 ? float(bps * 1.6) : bps;
    offset_bits_ = log2u(std::max(1u, uint32_t(bps * float(frame_) / 8.0 + 0.5))) + 2;
    uint32_t norm = rate;
    if (f.version == 2) for (const uint32_t r : {44100u, 22050u, 16000u, 11025u, 8000u}) if (rate >= r) { norm = r; break; }
    noise_ = true;
    double part;                                                   // of the band up to rate / 2
    switch (norm) {
    case 44100: part = 0.4; noise_ = bps1 < 0.61; break;
    case 22050: part = bps1 >= 0.72 ? 0.7 : 0.6; noise_ = bps1 < 1.16; break;
    case 16000: part = bps > 0.5 ? 0.5 : 0.3; break;
    case 11025: part = 0.7; break;
    case 8000: part = bps <= 0.625 ? 0.5 : 0.65; noise_ = bps <= 0.75; break;
    default: part = bps >= 0.8 ? 0.75 : bps >= 0.6 ? 0.6 : 0.5; break;
    }
    const float high = noise_ ? float(float(rate * 0.5) * part) : float(rate * 0.5);
    noise_level_ = (f.flags & 1) ? 0.02f : 0.04f;
    const uint32_t set = rate >= 32000 ? (bps1 < 0.72 ? 0 : bps1 < 1.16 ? 1 : 2) : 2;
    for (uint32_t c = 0; c < 2; ++c) code_[c] = &coef_pair(set).code[c];
    if (noise_) noise_table_ = noise_table();
    for (uint32_t s = 0; s < sizes_; ++s) transform_[s] = &wma_transform(frame_ >> s);

    std::memset(layout_, 0, sizeof(layout_));
    for (uint32_t s = 0; s < sizes_; ++s) {
        Layout& l = layout_[s];
        l.len = frame_ >> s;
        const uint32_t row = log2u(l.len) - 7;
        const uint8_t* fixed = f.version == 1 || row > 2 ? nullptr : rate >= 44100 ? kWmaBands44100[row] : rate >= 32000 ? kWmaBands32000[row]
                               : rate >= 22050 ? kWmaBands22050[row] : nullptr;
        if (fixed) {
            for (l.bands = 0; l.bands < fixed[0]; ++l.bands) l.band[l.bands + 1] = uint16_t(l.band[l.bands] + fixed[l.bands + 1]);
        } else {
            for (const uint32_t freq : kWmaCriticalFreq) {
                const uint32_t e = std::min(l.len, f.version == 1 ? (l.len * 2 * freq + rate / 2) / rate : (l.len * 2 * freq + rate * 2) / (4 * rate) * 4);
                if (e > l.band[l.bands] || f.version == 1) l.band[++l.bands] = uint16_t(e);
                if (e == l.len) break;
            }
            l.band[l.bands] = uint16_t(l.len);
        }
        l.coef_end = (frame_ - frame_ * 9 / 100) >> s;
        l.high_start = uint32_t(float(l.len * 2) * high / float(rate) + 0.5);
        l.high[0] = uint16_t(l.high_start);
        for (uint32_t i = 0; i < l.bands; ++i) {
            const uint32_t a = std::max<uint32_t>(l.band[i], l.high_start), e = std::min<uint32_t>(l.band[i + 1], l.coef_end);
            if (e > a) l.high[++l.high_bands] = uint16_t(e);
        }
    }
    if (!(f.flags & 1)) for (uint32_t i = 0; i < frame_; ++i) lsp_cos_.push_back(float(2.0 * std::cos(kPi * i / frame_)));
    if (f.flags & 2) rest_.resize(kReservoir);
    std::memset(&w_, 0, sizeof(w_));
    reset(0);
}

void Decoder::reset(uint64_t frame) {
    for (Channel& c : ch_) { std::memset(&c, 0, sizeof(c)); c.prev_len = frame_; }
    noise_at_ = uint32_t((frame * frame_ * f_.channels) & (kNoise - 1)); next_ = 0; sizes_known_ = false;
    left_ = 0; straddles_ = bad_ = false;
    rest_ok_ = counts_ = false; last_index_ = -1;
}

// ------------------------------------------------------------------------------------------------------------------------- blocks and frames

// With a bit reservoir a block is: 4 bits block number, 4 bits count of frames that end in it, where the first whole frame starts, the end of the frame that began
// in the block before, whole frames, the beginning of the next one.
uint32_t Decoder::begin(const uint8_t* block, bool first) {
    const uint32_t count = frames_in(block, first);
    block_ = block;
    left_ = count;
    bad_ = straddles_ = false;
    pos_ = 0;
    if (!(f_.flags & 2)) return count;

    const int32_t index = block[0] >> 4;
    const bool follows = last_index_ >= 0 && index == ((last_index_ + 1) & 15);
    if (follows) counts_ = true;
    else if (counts_) rest_ok_ = false;                            // this stream numbers its blocks and one is missing
    last_index_ = index;
    if (first) rest_ok_ = false;

    if ((block[0] & 15) == 0) {                                    // the frame is longer than the block
        const uint32_t n = f_.block_bytes - 1;
        if (rest_ok_ && rest_bytes_ + n <= kReservoir) { std::memcpy(rest_.data() + rest_bytes_, block + 1, n); rest_bytes_ += n; }
        else rest_ok_ = false;
        return 0;
    }
    Bits b(block, f_.block_bytes, 8);
    const uint32_t offset = b.get(offset_bits_ + 3);               // 0 as well when the frame before filled its block to the end: it is counted here, not there
    pos_ = b.pos() + offset;
    straddles_ = !first;
    if (pos_ > uint64_t(f_.block_bytes) * 8) { bad_ = true; rest_ok_ = false; return count; }
    if (rest_ok_) {
        const uint32_t n = (offset + 7) / 8;
        if (rest_bytes_ + n > kReservoir) rest_ok_ = false;
        else {
            for (uint32_t i = 0; i < n; ++i) rest_[rest_bytes_ + i] = uint8_t(b.get(8));      // reads past the offset: rest_end_ marks the end
            rest_end_ = uint64_t(rest_bytes_) * 8 + offset;
        }
    }
    if (left_ == 0) keep_rest();
    return count;
}

// After the last frame of a block: the bytes from there on belong to the next frame.
void Decoder::keep_rest() {
    if (!(f_.flags & 2)) return;
    const uint32_t at = uint32_t(pos_ >> 3);
    rest_ok_ = !bad_;
    if (!rest_ok_) return;
    rest_bytes_ = f_.block_bytes - at;
    rest_start_ = uint32_t(pos_ & 7);
    if (rest_bytes_ > kReservoir) { rest_ok_ = false; return; }
    std::memcpy(rest_.data(), block_ + at, rest_bytes_);
}

bool Decoder::frame(float* out) {
    const uint32_t noise_from = noise_at_;
    bool ok = false;
    if (left_) {
        --left_;
        if (straddles_) {
            straddles_ = false;
            if (rest_ok_) { Bits b(rest_.data(), size_t((rest_end_ + 7) / 8), rest_start_); ok = parse(b, rest_end_); }
            sizes_known_ = false;                                  // the first whole frame says its block sizes again
        } else if (!bad_) {
            Bits b(block_, f_.block_bytes, pos_);
            ok = parse(b, uint64_t(f_.block_bytes) * 8);
            if (ok) pos_ = b.pos(); else bad_ = true;
        }
        if (left_ == 0) keep_rest();
    }
    if (!ok) { skip_noise(noise_from); clear(); }
    synth(out);
    return ok;
}

// ------------------------------------------------------------------------------------------------------------------------- bits to spectra

bool Decoder::parse(Bits& b, uint64_t end) {
    w_.blocks = 0;
    for (uint32_t at = 0; at < frame_;) {
        uint32_t s = 0;
        if (f_.flags & 4) {
            if (!sizes_known_) { uint32_t before; if (!block_size(b, before) || !block_size(b, next_)) return false; sizes_known_ = true; }
            s = next_;
            if (!block_size(b, next_)) { sizes_known_ = false; return false; }
        }
        if (at + (frame_ >> s) > frame_ || !parse_block(b, end, w_.blocks, at, s)) { sizes_known_ = false; return false; }
        w_.size[w_.blocks++] = uint8_t(s);
        at += frame_ >> s;
    }
    return b.pos() <= end;
}

bool Decoder::parse_block(Bits& b, uint64_t end, uint32_t index, uint32_t at, uint32_t s) {
    const Layout& l = layout_[s];
    const uint32_t channels = f_.channels;
    const bool mid_side = channels == 2 && b.bit();
    bool coded[kMaxCh] = {}, any = false;
    for (uint32_t c = 0; c < channels; ++c) { coded[c] = b.bit() != 0; any = any || coded[c]; w_.silent[c][index] = !coded[c]; }
    if (!any) return true;

    uint32_t gain = 1;
    for (;;) {
        const uint32_t v = b.get(7);
        gain += v;
        if (v != 127) break;
        if (b.pos() > end || gain > 600) return false;
    }
    const uint32_t level_bits = gain < 15 ? 13 : gain < 32 ? 12 : gain < 40 ? 11 : gain < 45 ? 10 : 9;

    uint32_t count[kMaxCh];
    bool is_noise[kMaxCh][kMaxBands];
    int32_t noise_gain[kMaxCh][kMaxBands];
    for (uint32_t c = 0; c < channels; ++c) count[c] = l.coef_end - coef_start_;
    if (noise_) {
        for (uint32_t c = 0; c < channels; ++c) {
            if (!coded[c]) continue;
            for (uint32_t i = 0; i < l.high_bands; ++i) {
                is_noise[c][i] = b.bit() != 0;
                if (is_noise[c][i]) count[c] -= l.high[i + 1] - l.high[i];
            }
        }
        for (uint32_t c = 0; c < channels; ++c) {
            if (!coded[c]) continue;
            int32_t v = 0;
            bool have = false;
            for (uint32_t i = 0; i < l.high_bands; ++i) {
                if (!is_noise[c][i]) continue;
                v = have ? v + t_.gain.get(b) : int32_t(b.get(7)) - 19;
                have = true;
                noise_gain[c][i] = v;
            }
        }
    }

    if (s == 0 || b.bit()) {                                       // a new envelope; a short block may go on with the last one
        for (uint32_t c = 0; c < channels; ++c) {
            if (!coded[c]) continue;
            ch_[c].have_exponents = false;
            if (!(f_.flags & 1)) exponents_lsp(b, ch_[c], s);
            else if (!exponents_huffman(b, ch_[c], s)) return false;
            ch_[c].exponent_size = s;
            ch_[c].have_exponents = true;
        }
    }

    for (uint32_t c = 0; c < channels; ++c) {
        if (coded[c]) {
            if (!ch_[c].have_exponents) return false;
            float* x = w_.coef[c] + at;
            std::memset(x, 0, l.len * sizeof(float));
            if (!coefficients(b, *code_[c == 1 && mid_side], x, count[c], level_bits)) return false;
        }
        if (f_.version == 1 && channels == 2) b.skip((8 - (b.pos() & 7)) & 7);
    }
    if (b.pos() > end) return false;

    for (uint32_t c = 0; c < channels; ++c) {
        if (!coded[c]) continue;
        Channel& ch = ch_[c];
        float* x = w_.coef[c] + at;
        const uint32_t from = ch.exponent_size;
        // The inverse transform has a factor 2 / len of its own; WMA 1 is scaled by the square root instead.
        const float norm = (f_.version == 1 ? std::sqrt(float(l.len / 2)) : 1.0f) / (32768.0f * ch.exponent_max);
        const float mult = float(std::pow(10.0, gain * 0.05)) * norm;
        if (!noise_ && from == s && f_.version == 2 && (f_.flags & 1)) {               // the usual case; all edges are multiples of 4
            for (uint32_t k = 0; k < l.bands; ++k) {
                const f32x4 m = v_set1(ch.band[k] * mult);
                for (uint32_t i = l.band[k]; i < l.band[k + 1]; i += 4) v_store(x + i, v_mul(v_load(x + i), m));
            }
            continue;
        }
        if (!ch.stretched) stretch(ch);
        const float* env = ch.exponent;
        if (from != s) {
            for (uint32_t i = 0; i < l.len; ++i) env_[i] = env[(i << s) >> from];
            env = env_;
        }
        if (!noise_) {
            const f32x4 m = v_set1(mult);
            for (uint32_t i = 0; i < l.coef_end; i += 4) v_store(x + i, v_mul(v_mul(v_load(x + i), v_load(env + i)), m));      // both arrays go on to a multiple of 4
            if (coef_start_) { std::memmove(x + coef_start_, x, (l.len - coef_start_) * sizeof(float)); std::memset(x, 0, coef_start_ * sizeof(float)); }
            continue;
        }
        // Low bit rates: a little noise below every coefficient, noise with a transmitted level in some of the high bands, and noise at both ends.
        float power[kMaxBands], last = 1.0f;
        for (uint32_t k = 0; k < l.high_bands; ++k) {
            if (!is_noise[c][k]) continue;
            float e = 0;
            for (uint32_t i = l.high[k]; i < l.high[k + 1]; ++i) e += env[i] * env[i];
            last = power[k] = e / float(l.high[k + 1] - l.high[k]);
        }
        alignas(16) float y[kMaxFrame];
        const float* q = x;                                        // the coefficients are packed: noise bands have none
        auto noise = [&](uint32_t i) { return noise_table_[(noise_at_ + i) & (kNoise - 1)]; };
        auto coded_part = [&](uint32_t a, uint32_t e) { for (uint32_t i = a; i < e; ++i) y[i] = (*q++ + noise(i) * noise_level_) * env[i] * mult; };
        for (uint32_t i = 0; i < coef_start_; ++i) y[i] = noise(i) * noise_level_ * env[i] * mult;
        coded_part(coef_start_, l.high_start);
        for (uint32_t k = 0; k < l.high_bands; ++k) {
            if (!is_noise[c][k]) { coded_part(l.high[k], l.high[k + 1]); continue; }
            const float m = std::sqrt(power[k] / last) * float(std::pow(10.0, noise_gain[c][k] * 0.05)) * norm;
            for (uint32_t i = l.high[k]; i < l.high[k + 1]; ++i) y[i] = noise(i) * env[i] * m;
        }
        for (uint32_t i = l.coef_end; i < l.len; ++i) y[i] = noise(i) * noise_level_ * env[l.coef_end - 1] * mult;
        noise_at_ = (noise_at_ + l.len) & (kNoise - 1);
        std::memcpy(x, y, l.len * sizeof(float));
    }

    if (mid_side) {
        float *m = w_.coef[0] + at, *d = w_.coef[1] + at;
        if (!coded[0]) std::memset(m, 0, l.len * sizeof(float));
        if (!coded[1]) std::memcpy(d, m, l.len * sizeof(float));
        else for (uint32_t i = 0; i < l.len; i += 4) { const f32x4 a = v_load(m + i), e = v_load(d + i); v_store(m + i, v_add(a, e)); v_store(d + i, v_sub(a, e)); }
        w_.silent[0][index] = w_.silent[1][index] = false;
    }
    return true;
}

bool Decoder::exponents_huffman(Bits& b, Channel& c, uint32_t s) const {
    const Layout& l = layout_[s];
    int32_t e = 36;
    float top = 0;
    for (uint32_t i = 0; i < l.bands; ++i) {
        if (i == 0 && f_.version == 1) e = int32_t(b.get(5)) + 10;
        else e += t_.exponent.get(b);
        if (e < kExpMin || e > kExpMax) return false;
        const float v = t_.exp10_16[e - kExpMin];
        top = std::max(top, v);
        c.band[i] = v;
    }
    c.exponent_max = top;
    c.stretched = false;
    return true;
}

void Decoder::stretch(Channel& c) const {
    const Layout& l = layout_[c.exponent_size];
    for (uint32_t i = 0; i < l.bands; ++i) std::fill(c.exponent + l.band[i], c.exponent + l.band[i + 1], c.band[i]);
    c.stretched = true;
}

// The envelope as an all-pole filter given by its line spectral pairs: value = |A(w)|^-1/2.
void Decoder::exponents_lsp(Bits& b, Channel& c, uint32_t s) const {
    float lsp[kLspCount], top = 0;
    for (uint32_t i = 0; i < kLspCount; ++i) lsp[i] = kWmaLsp[i][b.get(i == 0 || i >= 8 ? 3 : 4)];
    for (uint32_t k = 0; k < layout_[s].len; ++k) {
        const float w = lsp_cos_[k];
        float even = 0.5f, odd = 0.5f;
        for (uint32_t i = 0; i < kLspCount; i += 2) { even *= w - lsp[i]; odd *= w - lsp[i + 1]; }
        const float power = odd * odd * (2.0f - w) + even * even * (2.0f + w);
        c.exponent[k] = 1.0f / std::sqrt(std::sqrt(std::max(power, 1e-20f)));
        top = std::max(top, c.exponent[k]);
    }
    c.exponent_max = top;
    c.stretched = true;
}

bool Decoder::coefficients(Bits& bits, const CoefCode& code, float* out, uint32_t count, uint32_t level_bits) const {
    Bits b = bits;                                                 // a copy that can live in registers
    const CoefCode::Pair* pairs = code.pairs.data();
    for (uint32_t at = 0; at < count;) {                           // a full block needs no end code
        uint64_t w = b.window();
        uint32_t used = 0;
        for (int k = 0; k < CoefCode::Quick::kPerWindow; ++k) {
            const CoefCode::Quick::Entry e = code.quick.at(w);
            const uint32_t next = at + uint32_t(e.step[1]);
            if (e.bits == 0 || next > count) goto other;
            out[at + uint32_t(e.step[0]) - 1] = float(e.level[0]);
            out[next - 1] = float(e.level[1]);
            at = next; used += e.bits; w <<= e.bits;
            if (at == count) break;
        }
        b.skip(used);
        continue;
    other:
        b.skip(used);
        w = b.window(); used = 0;                                  // one is enough: a code has up to 22 bits, an escape 24 more, and the sign
        const int sym = code.vlc.take(w, used);
        if (sym == 1) { b.skip(used); break; }
        uint32_t level;
        if (sym > 1) { level = pairs[sym].level; at += pairs[sym].run; }
        else {
            level = uint32_t(w >> (64 - level_bits)); w <<= level_bits;
            at += uint32_t(w >> (64 - frame_bits_)); w <<= frame_bits_;
            used += level_bits + frame_bits_;
        }
        if (at >= count) return false;
        out[at++] = w >> 63 ? float(int32_t(level)) : -float(int32_t(level));
        b.skip(used + 1);
    }
    bits = b;
    return true;
}

// ------------------------------------------------------------------------------------------------------------------------- spectra to samples

void Decoder::synth(float* out) {
    const uint32_t half_frame = frame_ / 2;
    for (uint32_t c = 0; c < f_.channels; ++c) {
        Channel& s = ch_[c];
        alignas(16) float buf[kMaxFrame + kMaxFrame / 2];          // overlap of the previous frame, then this frame's transforms
        std::memcpy(buf, s.overlap, half_frame * sizeof(float));
        for (uint32_t i = 0, at = 0; i < w_.blocks; ++i) {
            const uint32_t size = w_.size[i], len = frame_ >> size;
            float* x = buf + half_frame + at;
            if (w_.silent[c][i]) std::memset(x, 0, len * sizeof(float));
            else Imdct::run(*transform_[size], w_.coef[c] + at, x);
            const uint32_t span = std::min(s.prev_len, len), ws = log2u(frame_ / span);       // the shorter neighbour decides the window
            overlap(x, span / 2, transform_[ws]->rise.data(), transform_[ws]->fall.data());
            s.prev_len = len;
            at += len;
        }
        std::memcpy(out + size_t(c) * frame_, buf, frame_ * sizeof(float));
        std::memcpy(s.overlap, buf + frame_, half_frame * sizeof(float));
    }
}

void Decoder::tail(float* out) {
    const uint32_t s = sizes_known_ ? next_ : 0;                   // the last block was made to overlap with one of this size
    w_.blocks = 1u << s;
    for (uint32_t i = 0; i < w_.blocks; ++i) { w_.size[i] = uint8_t(s); w_.silent[0][i] = w_.silent[1][i] = true; }
    synth(out);
}

}  // namespace

std::unique_ptr<WmaDecoder> WmaDecoder::create(const WmaFormat& f) { return std::unique_ptr<WmaDecoder>(new (std::nothrow) Decoder(f)); }

bool WmaFormat::parse(const uint8_t* p, uint32_t size) {
    auto le16 = [&](uint32_t at) { return uint32_t(p[at] | (p[at + 1] << 8)); };
    auto le32 = [&](uint32_t at) { return le16(at) | (le16(at + 2) << 16); };
    if (size < 18) return false;
    const uint32_t tag = le16(0);
    if (tag != 0x0160 && tag != 0x0161) return false;
    version = tag == 0x0160 ? 1 : 2;
    channels = le16(2); sample_rate = le32(4); bytes_per_second = le32(8); block_bytes = le16(12);
    const uint32_t extra = std::min(le16(16), size - 18);
    flags = version == 1 ? (extra >= 4 ? le16(18 + 2) : 0) : (extra >= 6 ? le16(18 + 4) : 0);
    if (version == 2 && extra >= 8 && flags == 0x0D) flags &= ~4u;      // some files say variable block length and have none
    return channels >= 1 && channels <= kMaxCh && sample_rate >= 4000 && sample_rate <= 48000 && bytes_per_second >= 100 && bytes_per_second <= 200000 && block_bytes >= 16;
}

}  // namespace nuea
