// A small XMA encoder for tests: turns a signal into real XMA packets, so that no test needs a recorded file. It uses few features of the bitstream (one flat set of
// scale factors, every coefficient as an escape code) and makes large frames, which is what the tests want: most of them cross packets.
#pragma once

#include "nue/audio_codec.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

namespace xma_test {

#include "../../src/audio/codecs/xma_tables.inc"

constexpr double kPi = 3.14159265358979323846;

class BitWriter {
public:
    void put(uint64_t v, uint32_t n) { while (n--) bits.push_back(uint8_t((v >> n) & 1)); }
    std::vector<uint8_t> bits;
};

struct Stream {
    std::vector<uint8_t> packets;
    std::vector<uint32_t> frame_bit;                               // position of each frame, in bits from the start of the packets
    uint32_t channels = 0, frames = 0;
};

struct Options {
    uint32_t rate = 48000, channels = 1, frames = 8;
    std::function<uint32_t(uint32_t)> layout = [](uint32_t) { return 0u; };      // per frame: 0 = 512, 1 = 256+256, 2 = 128 x 4, 3 = 128+128+256
    uint32_t trim_start = 512, trim_end = 0;                       // written in the first and last frame
    bool mid_side = false;
    uint32_t skip = 0, metadata = 1;                               // packet headers
    double step = 28;                                              // quantiser, 0..30: 10^((58 - step) / 20) / 32768 per unit
};

template <class Sym> inline void put_symbol(BitWriter& b, const Sym* sym, const uint8_t* len, uint32_t count, uint32_t value) {
    uint64_t code = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (sym[i] == value) { b.put(code >> (32 - len[i]), len[i]); return; }
        code += 1ull << (32 - len[i]);
    }
}

inline uint32_t band_count(uint32_t len, uint32_t rate) {
    uint32_t n = 0, last = 0;
    for (const uint16_t f : kCriticalFreq) {
        const uint32_t e = ((len * 2 * f) / rate + 2) & ~3u;
        if (e > last) { ++n; last = std::min(e, len); }
        if (e >= len) break;
    }
    return n;
}

inline std::vector<uint32_t> cuts(uint32_t layout) {
    switch (layout) {
    case 1: return {256, 256};
    case 2: return {128, 128, 128, 128};
    case 3: return {128, 128, 256};
    default: return {512};
    }
}

// signal(channel, r): the sample at r on the decoder's own time line (the first frame gives r = 0 .. 511; its first half fades in).
inline Stream encode(const Options& o, const std::function<double(uint32_t, int64_t)>& signal) {
    std::vector<BitWriter> frames(o.frames);
    std::vector<uint32_t> lens, starts;                            // all subframes of the stream
    std::vector<uint32_t> first_sub;
    for (uint32_t f = 0; f < o.frames; ++f) {
        first_sub.push_back(uint32_t(lens.size()));
        uint32_t at = f * 512;
        for (const uint32_t l : cuts(o.layout(f))) { lens.push_back(l); starts.push_back(at); at += l; }
    }
    first_sub.push_back(uint32_t(lens.size()));
    const double gain = std::pow(10.0, (58.0 - o.step) / 20.0) / 32768.0;
    for (uint32_t f = 0; f < o.frames; ++f) {
        BitWriter& b = frames[f];
        b.put(0, 15);
        b.put(1, 1);
        uint32_t at = 0;
        for (uint32_t s = first_sub[f]; s < first_sub[f + 1]; ++s) {
            if (at != 384) { if (lens[s] == 512) b.put(0, 1); else b.put(lens[s] == 256 ? 2 : 3, 2); }
            at += lens[s];
        }
        if (o.channels > 1) b.put(0, 1);
        b.put(0, 8);
        const uint32_t ts = f == 0 ? o.trim_start : 0, te = f + 1 == o.frames ? o.trim_end : 0;
        if (ts || te) { b.put(1, 1); if (ts) b.put(1024 | ts, 11); else b.put(0, 1); if (te) b.put(1024 | te, 11); else b.put(0, 1); }
        else b.put(0, 1);
        for (uint32_t s = first_sub[f]; s < first_sub[f + 1]; ++s) {
            const uint32_t len = lens[s];
            const uint32_t before = std::min(len, s ? lens[s - 1] : 512), after = std::min(len, s + 1 < lens.size() ? lens[s + 1] : len);
            std::vector<double> spec[2];
            for (uint32_t c = 0; c < o.channels; ++c) {
                spec[c].resize(len);
                std::vector<double> x(2 * len);
                for (uint32_t n = 0; n < 2 * len; ++n) {
                    const double from_edge = n + 0.5 - len / 2.0, to_edge = 1.5 * len - n - 0.5;     // from the middle of each overlap
                    double w = 1.0;
                    if (from_edge < before / 2.0) w = from_edge < -(before / 2.0) ? 0.0 : std::sin(kPi / 2 * (from_edge / before + 0.5));
                    else if (to_edge < after / 2.0) w = to_edge < -(after / 2.0) ? 0.0 : std::sin(kPi / 2 * (to_edge / after + 0.5));
                    x[n] = w == 0.0 ? 0.0 : w * signal(c, int64_t(starts[s]) + 256 - int64_t(len / 2) + n);
                }
                for (uint32_t k = 0; k < len; ++k) {
                    double v = 0;
                    for (uint32_t n = 0; n < 2 * len; ++n) v -= x[n] * std::cos(kPi / len * (n + 0.5 + len / 2.0) * (k + 0.5));
                    spec[c][k] = v;
                }
            }
            if (o.channels == 2 && o.mid_side)
                for (uint32_t k = 0; k < len; ++k) { const double l = spec[0][k], r = spec[1][k]; spec[0][k] = (l + r) / 2; spec[1][k] = (r - l) / 2; }
            b.put(0, 2);
            if (o.channels == 2) { b.put(0, 1); b.put(o.mid_side ? 1 : 2, 2); }
            uint32_t count_bits = 1;
            while ((1u << count_bits) <= (len + 3) / 4) ++count_bits;
            for (uint32_t c = 0; c < o.channels; ++c) b.put(1, 1);
            b.put(1, 1);
            for (uint32_t c = 0; c < o.channels; ++c) b.put(0, count_bits);
            b.put(32, 6); b.put(uint32_t(o.step), 5);              // step -32: the rest of the way down follows in 5 bits
            if (o.channels > 1) b.put(0, 3 + o.channels);
            for (uint32_t c = 0; c < o.channels; ++c) {
                if (s != first_sub[f]) { b.put(0, 1); continue; }
                b.put(0, 2);
                for (uint32_t k = 0; k < band_count(len, o.rate); ++k) put_symbol(b, kSfSym, kSfLen, sizeof(kSfLen), 60);
            }
            uint32_t run_bits = 0;
            while ((1u << run_bits) < len) ++run_bits;
            for (uint32_t c = 0; c < o.channels; ++c) {
                b.put(0, 1);
                uint32_t zeros = 0;
                for (uint32_t k = 0; k < len; ++k) {
                    const long q = std::lround(spec[c][k] / gain);
                    if (q == 0) { ++zeros; continue; }
                    const uint32_t m = uint32_t(std::labs(q));
                    put_symbol(b, kCoef0Sym, kCoef0Len, sizeof(kCoef0Len), 0);
                    if (m < 256) { b.put(0, 1); b.put(m, 8); } else if (m < 65536) { b.put(2, 2); b.put(m, 16); } else { b.put(6, 3); b.put(m, 24); }
                    if (zeros == 0) b.put(0, 1); else if (zeros <= 4) { b.put(2, 2); b.put(zeros - 1, 2); } else { b.put(6, 3); b.put(zeros - 4, run_bits); }
                    b.put(q > 0, 1);
                    zeros = 0;
                }
                if (zeros) put_symbol(b, kCoef0Sym, kCoef0Len, sizeof(kCoef0Len), 1);
            }
        }
        b.put(0, 2);
        const uint32_t size = uint32_t(b.bits.size());
        for (uint32_t i = 0; i < 15; ++i) b.bits[i] = uint8_t((size >> (14 - i)) & 1);
    }
    // packets
    Stream out;
    out.channels = o.channels; out.frames = o.frames;
    constexpr uint32_t payload = (NUE_XMA_PACKET_BYTES - 4) * 8;
    std::vector<uint8_t> bits;
    std::vector<size_t> at;
    for (auto& f : frames) { at.push_back(bits.size()); bits.insert(bits.end(), f.bits.begin(), f.bits.end()); }
    const size_t packets = (bits.size() + payload - 1) / payload;
    std::vector<uint32_t> first(packets, 0x7fff), count(packets, 0);
    for (size_t f = 0; f < at.size(); ++f) {
        const size_t p = at[f] / payload;
        if (count[p]++ == 0) first[p] = uint32_t(at[f] % payload);
        if (f + 1 < at.size() && at[f + 1] / payload == p) bits[at[f + 1] - 1] = 1;      // more frames in this packet
        out.frame_bit.push_back(uint32_t(p * NUE_XMA_PACKET_BYTES * 8 + 32 + at[f] % payload));
    }
    bits.resize(packets * payload, 0);
    out.packets.assign(packets * NUE_XMA_PACKET_BYTES, 0);
    for (size_t p = 0; p < packets; ++p) {
        uint8_t* d = &out.packets[p * NUE_XMA_PACKET_BYTES];
        const uint32_t h = (count[p] << 26) | (first[p] << 11) | (o.metadata << 8) | o.skip;
        d[0] = uint8_t(h >> 24); d[1] = uint8_t(h >> 16); d[2] = uint8_t(h >> 8); d[3] = uint8_t(h);
        for (uint32_t i = 0; i < payload; ++i) d[4 + i / 8] = uint8_t(d[4 + i / 8] | (bits[p * payload + i] << (7 - i % 8)));
    }
    return out;
}

inline double sine(double freq, double rate, double amp, int64_t r) { return amp * std::sin(2 * kPi * freq * double(r) / rate); }

}  // namespace xma_test
