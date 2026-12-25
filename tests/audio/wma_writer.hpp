// A small WMA 1 / WMA 2 encoder and ASF writer for tests, so that no test needs a recorded file. It has no psychoacoustics: a fixed envelope, every coefficient
// quantised with one step, frames as large as they get. The bitstream features are all there: block switching, bit reservoir, run / level codes and escapes,
// both envelope codings, mid / side, noise bands.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <vector>

namespace wma_test {

#include "../../src/audio/codecs/wma_tables.inc"

constexpr double kPi = 3.14159265358979323846;

struct Options {
    uint32_t version = 2, rate = 44100, channels = 2, frames = 40;
    uint32_t bytes_per_second = 20002, block_bytes = 7431, flags = 15;           // flags: 1 Huffman envelope, 2 bit reservoir, 4 variable blocks, 8 / 16 smaller blocks
    std::function<std::vector<uint32_t>(uint32_t)> layout = [](uint32_t) { return std::vector<uint32_t>{0}; };     // per frame: sizes of its blocks, 0 = whole frame, 1 = half ...
    bool mid_side = false, reuse_envelope = false;
    int slope = 1;                                                 // the envelope goes up and down by this many steps from band to band
    int gain = 92;                                                 // quantiser step in dB
    int noise_gain = 0;                                            // > 0: all high bands are noise with this level
    uint32_t fill_every = 0;                                       // n > 0: every n-th frame is the last of its block and fills it to the end, so it counts for the next one
    std::function<bool(uint32_t, uint32_t)> coded = [](uint32_t, uint32_t) { return true; };       // (frame, channel)
};

struct Stream {
    Options o;
    uint32_t frame_samples = 0;
    std::vector<uint8_t> blocks;                                   // block_bytes each
    std::vector<uint32_t> first_frame;                             // number of the first frame that ends in each block
    uint32_t frames = 0;                                           // whole frames in the blocks
    uint32_t block_count() const { return uint32_t(blocks.size() / o.block_bytes); }
};

class BitWriter {
public:
    void put(uint64_t v, uint32_t n) { while (n--) bits.push_back(uint8_t((v >> n) & 1)); }
    template <class Sym> void symbol(const Sym* sym, const uint8_t* len, uint32_t count, uint32_t value) {
        uint64_t code = 0;
        for (uint32_t i = 0; i < count; ++i) {
            if (sym[i] == value) { put(code >> (32 - len[i]), len[i]); return; }
            code += 1ull << (32 - len[i]);
        }
    }
    std::vector<uint8_t> bits;
};

struct CodeTable { const uint16_t* sym; const uint8_t* len; uint32_t count; const uint16_t* runs; uint32_t levels; };
inline CodeTable code_table(uint32_t i) {
#define T(n) {kWmaCoefSym##n, kWmaCoefLen##n, uint32_t(sizeof(kWmaCoefLen##n)), kWmaRuns##n, uint32_t(sizeof(kWmaRuns##n) / 2)}
    static const CodeTable t[6] = {T(0), T(1), T(2), T(3), T(4), T(5)};
#undef T
    return t[i];
}

struct Model {                                                     // what the decoder derives from the format
    uint32_t frame_bits, frame, sizes = 1, size_bits = 0, offset_bits, set;
    bool noise;
    double high;
    static uint32_t log2(uint32_t v) { uint32_t n = 0; while (v >>= 1) ++n; return n; }
    explicit Model(const Options& o) {
        frame_bits = o.rate <= 16000 ? 9 : o.rate <= 22050 || (o.rate <= 32000 && o.version == 1) ? 10 : 11;
        frame = 1u << frame_bits;
        if (o.flags & 4) { sizes = std::min(((o.flags >> 3) & 3) + 1 + (o.bytes_per_second * 8 / o.channels >= 32000 ? 2 : 0), frame_bits - 7) + 1; size_bits = log2(sizes - 1) + 1; }
        const double bps = o.bytes_per_second * 8.0 / (o.channels * o.rate), b = o.channels == 2 ? bps * 1.6 : bps;
        offset_bits = log2(uint32_t(bps * frame / 8 + 0.5)) + 2;
        set = o.rate >= 32000 ? (b < 0.72 ? 0 : b < 1.16 ? 1 : 2) : 2;
        uint32_t r = o.rate;
        if (o.version == 2) for (const uint32_t n : {44100u, 22050u, 16000u, 11025u, 8000u}) if (o.rate >= n) { r = n; break; }
        noise = r == 44100 ? b < 0.61 : r == 22050 ? b < 1.16 : r == 8000 ? bps <= 0.75 : true;
        high = o.rate * 0.5 * (r == 44100 ? 0.4 : r == 22050 ? (b >= 0.72 ? 0.7 : 0.6) : r == 16000 ? (bps > 0.5 ? 0.5 : 0.3) : r == 11025 ? 0.7 : r == 8000 ? (bps <= 0.625 ? 0.5 : 0.65)
                               : bps >= 0.8 ? 0.75 : bps >= 0.6 ? 0.6 : 0.5);
    }
    std::vector<uint32_t> bands(const Options& o, uint32_t len) const {                             // edges
        std::vector<uint32_t> e{0};
        const uint32_t row = log2(len) - 7;
        const uint8_t* t = o.version == 1 || row > 2 ? nullptr : o.rate >= 44100 ? kWmaBands44100[row] : o.rate >= 32000 ? kWmaBands32000[row] : o.rate >= 22050 ? kWmaBands22050[row] : nullptr;
        if (t) { for (uint32_t i = 0; i < t[0]; ++i) e.push_back(e.back() + t[1 + i]); return e; }
        for (const uint32_t f : kWmaCriticalFreq) {
            const uint32_t x = std::min(len, o.version == 1 ? (len * 2 * f + o.rate / 2) / o.rate : (len * 2 * f + 2 * o.rate) / (4 * o.rate) * 4);
            if (x > e.back() || o.version == 1) e.push_back(x);
            if (x == len) break;
        }
        return e;
    }
};

// signal(channel, r): the sample at r on the decoder's time line (frame f of the output covers r = f * frame ...; its first half still fades in at f = 0).
inline Stream encode(const Options& o, const std::function<double(uint32_t, int64_t)>& signal) {
    const Model m(o);
    std::vector<uint32_t> size, start, first;                      // blocks of the whole stream
    for (uint32_t f = 0; f < o.frames; ++f) {
        first.push_back(uint32_t(size.size()));
        uint32_t at = f * m.frame;
        for (const uint32_t s : o.layout(f)) { size.push_back(s); start.push_back(at); at += m.frame >> s; }
    }
    first.push_back(uint32_t(size.size()));

    // Frames are packed into blocks as they come: the block being filled holds the end of a frame that began before it (`offset` bits), then whole frames.
    // A frame that ends exactly with a block counts as one that crosses into the next, with 0 bits there. The encoder of real files does it like that.
    Stream out;
    out.o = o; out.frame_samples = m.frame; out.frames = o.frames;
    const uint32_t head = 8 + m.offset_bits + 3, room = o.block_bytes * 8;
    std::vector<uint8_t> body;
    uint32_t whole = 0, offset = 0, ended = 0;
    bool crossing = false;                                         // a frame that began before the block ends in it
    auto emit = [&](uint32_t count, const std::vector<uint8_t>& bits) {
        BitWriter w;
        if (o.flags & 2) { w.put(out.block_count() & 15, 4); w.put(count, 4); if (count) w.put(offset, m.offset_bits + 3); }
        w.bits.insert(w.bits.end(), bits.begin(), bits.end());
        const size_t at = out.blocks.size();
        out.blocks.resize(at + o.block_bytes, 0);
        for (size_t i = 0; i < w.bits.size(); ++i) out.blocks[at + i / 8] = uint8_t(out.blocks[at + i / 8] | (w.bits[i] << (7 - i % 8)));
        out.first_frame.push_back(ended);
    };
    auto flush = [&] { emit(1 + whole, body); ended += whole + crossing; whole = offset = 0; crossing = false; body.clear(); };
    std::vector<double> env, cosine;                               // the envelope as sent last, relative to its maximum
    uint32_t env_size = 0;

    for (uint32_t f = 0; f < o.frames; ++f) {
        BitWriter b;
        const bool full = (o.flags & 2) ? whole == 0 : f == 0;   // the first frame that begins in a block says all its block sizes
        for (uint32_t k = first[f]; k < first[f + 1]; ++k) {
            const uint32_t s = size[k], len = m.frame >> s;
            const uint32_t before = k ? m.frame >> size[k - 1] : m.frame, after = k + 1 < size.size() ? m.frame >> size[k + 1] : len;
            if (o.flags & 4) {
                if (full && k == first[f]) { b.put(m.log2(m.frame / before), m.size_bits); b.put(s, m.size_bits); }
                b.put(m.log2(m.frame / after), m.size_bits);
            }
            if (o.channels == 2) b.put(o.mid_side, 1);
            bool coded[2] = {o.coded(f, 0), o.channels == 2 && o.coded(f, 1)};
            for (uint32_t c = 0; c < o.channels; ++c) b.put(coded[c], 1);
            if (!coded[0] && !coded[1]) continue;
            int g = o.gain - 1 - int(s) * 6;                       // smaller transforms have smaller coefficients
            if (o.version == 1) g -= int(std::lround(10 * std::log10(len / 2.0)));                 // and version 1 scales by the root of the length
            const double step = std::pow(10.0, (g + 1) * 0.05) * (o.version == 1 ? std::sqrt(len / 2.0) : 1.0) / 32768.0;
            const uint32_t level_bits = g + 1 < 15 ? 13 : g + 1 < 32 ? 12 : g + 1 < 40 ? 11 : g + 1 < 45 ? 10 : 9;
            for (; g >= 127; g -= 127) b.put(127, 7);
            b.put(uint32_t(g), 7);

            const uint32_t skip = o.version == 1 ? 3 : 0, end = (m.frame - m.frame * 9 / 100) >> s;
            const std::vector<uint32_t> edges = m.bands(o, len);
            uint32_t n = end - skip;
            if (m.noise) {
                std::vector<uint32_t> width;
                const uint32_t from = uint32_t(len * 2 * m.high / o.rate + 0.5);
                for (size_t i = 0; i + 1 < edges.size(); ++i) { const uint32_t a = std::max(edges[i], from), e = std::min(edges[i + 1], end); if (e > a) width.push_back(e - a); }
                for (uint32_t c = 0; c < o.channels; ++c) if (coded[c]) for (size_t i = 0; i < width.size(); ++i) b.put(o.noise_gain > 0, 1);
                if (o.noise_gain > 0) {
                    for (const uint32_t w : width) n -= w;
                    for (uint32_t c = 0; c < o.channels; ++c)
                        if (coded[c]) for (size_t i = 0; i < width.size(); ++i) { if (i) b.symbol(kWmaGainSym, kWmaGainLen, sizeof(kWmaGainLen), 18); else b.put(uint32_t(o.noise_gain + 19), 7); }
                }
            }

            // envelope
            const bool sent = s == 0 || !o.reuse_envelope || k == 0 || full;
            if (s) b.put(sent, 1);
            if (sent) {
                env.assign(len, 0);
                env_size = s;
                if (o.flags & 1) {
                    int e = 36, top = -99;
                    std::vector<int> v;
                    for (size_t i = 0; i + 1 < edges.size(); ++i) { v.push_back(30 + o.slope * (int(i % 6) < 3 ? int(i % 6) : 6 - int(i % 6))); top = std::max(top, v.back()); }
                    for (size_t i = 0; i + 1 < edges.size(); ++i) for (uint32_t j = edges[i]; j < edges[i + 1]; ++j) env[j] = std::pow(10.0, (v[i] - top) / 16.0);
                    for (uint32_t c = 0; c < o.channels; ++c) {
                        if (!coded[c]) continue;
                        for (size_t i = 0; i < v.size(); ++i) {
                            if (i == 0 && o.version == 1) b.put(uint32_t(v[0] - 10), 5);
                            else b.symbol(kWmaExpSym, kWmaExpLen, sizeof(kWmaExpLen), uint32_t(v[i] - e + 60));
                            e = v[i];
                        }
                        e = 36;
                    }
                } else {
                    const uint32_t index[10] = {2, 5, 6, 7, 8, 7, 6, 8, 3, 4};
                    double top = 0;
                    for (uint32_t j = 0; j < len; ++j) {
                        const double w = 2 * std::cos(kPi * j / m.frame);
                        double p = 0.5, q = 0.5;
                        for (uint32_t i = 0; i < 10; i += 2) { q *= w - kWmaLsp[i][index[i]]; p *= w - kWmaLsp[i + 1][index[i + 1]]; }
                        env[j] = std::pow(p * p * (2 - w) + q * q * (2 + w), -0.25);
                        top = std::max(top, env[j]);
                    }
                    for (double& v : env) v /= top;
                    for (uint32_t c = 0; c < o.channels; ++c) if (coded[c]) for (uint32_t i = 0; i < 10; ++i) b.put(index[i], i == 0 || i >= 8 ? 3 : 4);
                }
            }

            // spectra
            std::vector<double> spec[2];
            for (uint32_t c = 0; c < o.channels; ++c) {
                spec[c].resize(len);
                std::vector<double> x(2 * len);
                for (uint32_t i = 0; i < 2 * len; ++i) {
                    const double from_edge = i + 0.5 - len / 2.0, to_edge = 1.5 * len - i - 0.5, l = std::min(len, before), r = std::min(len, after);
                    double w = 1.0;
                    if (from_edge < l / 2) w = from_edge < -l / 2 ? 0.0 : std::sin(kPi / 2 * (from_edge / l + 0.5));
                    else if (to_edge < r / 2) w = to_edge < -r / 2 ? 0.0 : std::sin(kPi / 2 * (to_edge / r + 0.5));
                    x[i] = w == 0.0 ? 0.0 : w * signal(c, int64_t(start[k]) + m.frame / 2 - int64_t(len / 2) + i);
                }
                // MDCT by folding into a DCT-IV; the cosines repeat after 8 len
                if (cosine.size() != 8 * size_t(len)) { cosine.resize(8 * size_t(len)); for (size_t i = 0; i < cosine.size(); ++i) cosine[i] = std::cos(2 * kPi * double(i) / double(cosine.size())); }
                std::vector<double> d(len);
                const uint32_t h = len / 2;
                for (uint32_t i = 0; i < h; ++i) { d[h + i] = x[i] - x[len - 1 - i]; d[i] = -x[len + h - 1 - i] - x[len + h + i]; }
                for (uint32_t j = 0; j < len; ++j) {
                    double v = 0;
                    const size_t dt = size_t(2 * j + 1) * 2 % cosine.size();
                    size_t at = 2 * j + 1;
                    for (uint32_t i = 0; i < len; ++i) { v -= d[i] * cosine[at]; at += dt; if (at >= cosine.size()) at -= cosine.size(); }
                    spec[c][j] = v;
                }
            }
            if (o.channels == 2 && o.mid_side)
                for (uint32_t j = 0; j < len; ++j) { const double l = spec[0][j], r = spec[1][j]; spec[0][j] = (l + r) / 2; spec[1][j] = (l - r) / 2; }
            for (uint32_t c = 0; c < o.channels; ++c) {
                if (coded[c]) {
                    const CodeTable t = code_table(2 * m.set + (c == 1 && o.mid_side));
                    uint32_t zeros = 0, last = 0;
                    for (uint32_t j = 0; j < n; ++j) {
                        const uint32_t e = (m.noise ? j + skip : j);              // version 1 without noise takes the envelope three places lower
                        const long q = std::min(511l, std::max(-511l, std::lround(spec[c][j + skip] / (env[(e << s) >> env_size] * step))));
                        if (q == 0) { ++zeros; continue; }
                        const uint32_t level = uint32_t(std::labs(q));
                        if (level <= t.levels && zeros < t.runs[level - 1]) {
                            uint32_t sym = 2 + zeros;
                            for (uint32_t i = 0; i + 1 < level; ++i) sym += t.runs[i];
                            b.symbol(t.sym, t.len, t.count, sym);
                        } else { b.symbol(t.sym, t.len, t.count, 0); b.put(level, level_bits); b.put(zeros, m.frame_bits); }
                        b.put(q > 0, 1);
                        zeros = 0; last = j + 1;
                    }
                    if (last < n) b.symbol(t.sym, t.len, t.count, 1);
                }
                // version 1 pads to a byte of the block; the padding is put in when the frame gets its place, see below
                if (o.version == 1 && o.channels == 2) b.bits.push_back(2);
            }
        }

        // Places the version 1 padding, then the frame.
        std::vector<uint8_t> bits;
        const size_t at = (o.flags & 2) ? head + body.size() : 0;
        for (const uint8_t v : b.bits) if (v < 2) bits.push_back(v); else while ((at + bits.size()) & 7) bits.push_back(0);
        if (!(o.flags & 2)) {
            if (bits.size() > room) return Stream{};               // the test asked for too small blocks
            emit(0, bits); ++ended;
            continue;
        }
        const size_t space = room - at;
        if (o.fill_every && f % o.fill_every == 1 && bits.size() < space) bits.resize(space, 0);
        if (bits.size() < space) {
            if (++whole > 14) return Stream{};                     // too large blocks
            body.insert(body.end(), bits.begin(), bits.end());
            continue;
        }
        body.insert(body.end(), bits.begin(), bits.begin() + space);
        flush();
        size_t used = space;
        for (; bits.size() - used > room - head; used += room - 8) {       // whole blocks inside the frame
            if (bits.size() - used <= room - 8) return Stream{};
            emit(0, std::vector<uint8_t>(bits.begin() + used, bits.begin() + used + (room - 8)));
        }
        body.assign(bits.begin() + used, bits.end());
        offset = uint32_t(body.size());
        crossing = true;
    }
    if (whole || crossing) flush();
    return out;
}

// ------------------------------------------------------------------------------------------------------------------------- ASF

struct AsfOptions {
    enum Mode { kSingle, kSeveral, kPieces, kCompressed, kSpread } mode = kSingle;      // payloads: one object per packet, up to three, cut in pieces, compressed form, chunks interleaved over 3 blocks
    enum Times { kGood, kNone } times = kGood;
    uint32_t preroll = 1579, stream = 1;
    bool other_stream = false;                                     // payloads of a second stream in between
    bool encrypted = false;
    uint32_t tag = 0;                                              // format tag to write instead of the right one
};

inline std::vector<uint8_t> asf(const Stream& s, const AsfOptions& a = {}) {
    const Options& o = s.o;
    struct Bytes {
        std::vector<uint8_t> v;
        Bytes& le(uint64_t x, uint32_t n) { for (uint32_t i = 0; i < n; ++i) v.push_back(uint8_t(x >> (8 * i))); return *this; }
        Bytes& guid(const char* g) {                               // as in the specification: 75B22630-668E-11CF-A6D9-00AA0062CE6C
            static const int order[16] = {6, 4, 2, 0, 11, 9, 16, 14, 19, 21, 24, 26, 28, 30, 32, 34};
            for (const int i : order) { auto h = [](char c) { return c <= '9' ? c - '0' : c - 'A' + 10; }; v.push_back(uint8_t(h(g[i]) * 16 + h(g[i + 1]))); }
            return *this;
        }
        Bytes& add(const std::vector<uint8_t>& x) { v.insert(v.end(), x.begin(), x.end()); return *this; }
    };
    const uint32_t per_object = a.mode == AsfOptions::kSpread ? 3 : 1, object = o.block_bytes * per_object, chunk = o.block_bytes / 8;
    const uint32_t objects = s.block_count() / per_object;

    auto time = [&](uint32_t i) -> uint32_t {
        if (a.times == AsfOptions::kNone) return 0;
        const double f = i == 0 ? 0 : s.first_frame[i * per_object] - ((o.flags & 2) ? 0.8 : 0.0);
        return a.preroll + uint32_t(f * s.frame_samples * 1000.0 / o.rate + 0.5);
    };
    auto data = [&](uint32_t i) {
        std::vector<uint8_t> d(s.blocks.begin() + size_t(i) * object, s.blocks.begin() + size_t(i + 1) * object);
        if (per_object == 1) return d;
        std::vector<uint8_t> r(object);                            // chunk c of virtual packet p goes to place c * 3 + p of the interleaved order
        const uint32_t per = o.block_bytes / chunk;
        for (uint32_t k = 0; k < per * per_object; ++k) std::copy_n(&d[k * chunk], chunk, &r[(k / per_object + k % per_object * per) * chunk]);
        return r;
    };

    // Payloads, then packets.
    struct Payload { uint32_t object, offset, size; };
    std::vector<std::vector<Payload>> packets;
    const uint32_t head = 14, each = 17;                           // sizes of the fields written below
    uint32_t packet = 0;
    if (a.mode == AsfOptions::kPieces) {                           // packets smaller than an object
        packet = head + 2 * (each + object * 2 / 5);
        uint32_t at = 0, i = 0;
        while (i < objects) {
            std::vector<Payload> p;
            for (uint32_t k = 0; k < 2 && i < objects; ++k) {
                const uint32_t n = std::min(object * 2 / 5, object - at);
                p.push_back({i, at, n});
                at += n;
                if (at == object) { at = 0; ++i; }
            }
            packets.push_back(p);
        }
    } else {
        const uint32_t n = a.mode == AsfOptions::kSeveral || a.mode == AsfOptions::kCompressed ? 3 : 1;
        packet = head + n * (each + object) + (a.other_stream ? 60 : 0) + 9;
        for (uint32_t i = 0; i < objects; i += n) {
            packets.emplace_back();
            for (uint32_t k = i; k < std::min(objects, i + n); ++k) packets.back().push_back({k, 0, object});
        }
    }
    std::vector<uint8_t> body;
    for (const auto& list : packets) {
        Bytes b;
        const bool many = a.mode != AsfOptions::kSingle && a.mode != AsfOptions::kSpread, small = a.mode == AsfOptions::kCompressed;
        b.le(0x82, 1).le(0, 2);                                    // error correction data
        b.le((many ? 1 : 0) | (2 << 3), 1).le(0x5D, 1);            // padding in 2 bytes; number 1, offset 4, replicated length 1 byte
        const size_t pad_at = b.v.size();
        b.le(0, 2).le(time(list[0].object), 4).le(0, 2);
        const uint32_t count = small ? 1 : uint32_t(list.size()) + a.other_stream;
        if (many) b.le(count | (2 << 6), 1);                       // payload lengths in 2 bytes
        if (small) {
            uint32_t total = 0;
            for (const Payload& p : list) total += 1 + p.size;
            b.le(a.stream | 0x80, 1).le(list[0].object & 255, 1).le(time(list[0].object), 4).le(1, 1).le(1, 1).le(total, 2);
            for (const Payload& p : list) b.le(p.size, 1).add(data(p.object));
        } else for (size_t i = 0; i < list.size(); ++i) {
            const Payload& p = list[i];
            if (many && a.other_stream && i == 0) { b.le(9, 1).le(0, 1).le(0, 4).le(8, 1).le(20, 4).le(0, 4).le(20, 2); b.v.resize(b.v.size() + 20, 0xEE); }
            b.le(a.stream | 0x80, 1).le(p.object & 255, 1).le(p.offset, 4).le(8, 1).le(object, 4).le(time(p.object), 4);
            if (many) b.le(p.size, 2);
            const std::vector<uint8_t> d = data(p.object);
            b.v.insert(b.v.end(), d.begin() + p.offset, d.begin() + p.offset + p.size);
        }
        const uint32_t padding = packet - uint32_t(b.v.size());
        b.v[pad_at] = uint8_t(padding); b.v[pad_at + 1] = uint8_t(padding >> 8);
        b.v.resize(packet, 0);
        body.insert(body.end(), b.v.begin(), b.v.end());
    }

    const char* zero = "00000000-0000-0000-0000-000000000000";
    Bytes format;
    format.le(a.tag ? a.tag : o.version == 1 ? 0x160 : 0x161, 2).le(o.channels, 2).le(o.rate, 4).le(o.bytes_per_second, 4).le(o.block_bytes, 2).le(16, 2);
    if (o.version == 1) format.le(4, 2).le(0, 2).le(o.flags, 2); else format.le(10, 2).le(0x8800, 4).le(o.flags, 2).le(0, 4);
    Bytes spread;
    if (a.mode == AsfOptions::kSpread) spread.le(3, 1).le(o.block_bytes, 2).le(chunk, 2).le(1, 2).le(0, 1); else spread.le(1, 1).le(o.block_bytes, 2).le(o.block_bytes, 2).le(1, 2).le(0, 1);
    Bytes props;
    const uint64_t play = uint64_t(s.frames) * s.frame_samples * 10000000ull / o.rate + a.preroll * 10000ull;
    props.guid("8CABDCA1-A947-11CF-8EE4-00C00C205365").le(104, 8).guid(zero).le(0, 8).le(0, 8).le(packets.size(), 8).le(play, 8).le(play, 8).le(a.preroll, 8).le(2, 4).le(packet, 4).le(packet, 4).le(o.bytes_per_second * 8, 4);
    Bytes stream;
    stream.guid("B7DC0791-A9B7-11CF-8EE6-00C00C205365").le(78 + format.v.size() + spread.v.size(), 8).guid("F8699E40-5B4D-11CF-A8FD-00805F5C442B").guid("BFC3CD50-618F-11CF-8BB2-00AA00B4E220")
        .le(0, 8).le(format.v.size(), 4).le(spread.v.size(), 4).le(a.stream, 2).le(0, 4).add(format.v).add(spread.v);
    Bytes other;                                                   // something to step over, or the mark of an encrypted file
    other.guid(a.encrypted ? "2211B3FB-BD23-11D2-B4B7-00A0C955FC6E" : "86D15240-311D-11D0-A3A4-00A0C90348F6").le(44, 8).guid(zero).le(0, 4);
    Bytes file;
    file.guid("75B22630-668E-11CF-A6D9-00AA0062CE6C").le(30 + props.v.size() + stream.v.size() + other.v.size(), 8).le(3, 4).le(0x0201, 2).add(props.v).add(other.v).add(stream.v);
    file.guid("75B22636-668E-11CF-A6D9-00AA0062CE6C").le(50 + body.size(), 8).guid(zero).le(packets.size(), 8).le(0x0101, 2).add(body);
    return file.v;
}

}  // namespace wma_test
