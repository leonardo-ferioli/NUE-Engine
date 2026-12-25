// XMA (Xbox 360) decoding: frames, files, loops, damage. Every stream is made here by xma_writer.hpp.
#include "nue/audio_codec.h"

#include "nue_test.h"
#include "xma_writer.hpp"

#include <random>

using namespace xma_test;

namespace {

double tone(uint32_t c, int64_t r) { return sine(c ? 3111 : 997, 48000, 0.4, r) + sine(c ? 220 : 7000, 48000, 0.2, r); }

// All frames of one stream through the frame functions, joined payloads. Interleaved f32 from the planar output.
struct Decoded { std::vector<float> f32; std::vector<int16_t> s16; std::vector<float> tail; nue_xma_frame last{}; uint32_t bad = 0; };
Decoded decode(const Stream& s, uint32_t rate) {
    Decoded d;
    nue_xma_decoder a = nullptr, b = nullptr;
    CHECK_EQ(nue_xma_decoder_create(rate, s.channels, &a), NUE_OK);
    CHECK_EQ(nue_xma_decoder_create(rate, s.channels, &b), NUE_OK);
    std::vector<uint8_t> payload;
    for (size_t p = 0; p < s.packets.size(); p += NUE_XMA_PACKET_BYTES) payload.insert(payload.end(), s.packets.begin() + p + 4, s.packets.begin() + p + NUE_XMA_PACKET_BYTES);
    for (const uint32_t bit : s.frame_bit) {
        const uint32_t packet = bit / (NUE_XMA_PACKET_BYTES * 8), in = bit % (NUE_XMA_PACKET_BYTES * 8);
        const uint64_t at = uint64_t(packet) * (NUE_XMA_PACKET_BYTES - 4) * 8 + in - 32;
        float f[1024]; int16_t i[1024];
        if (nue_xma_decode_frame_f32(a, payload.data(), payload.size(), at, f, &d.last) != NUE_OK) ++d.bad;
        if (nue_xma_decode_frame_s16(b, payload.data(), payload.size(), at, i, nullptr) != NUE_OK) ++d.bad;
        for (uint32_t k = 0; k < 512; ++k) for (uint32_t c = 0; c < s.channels; ++c) d.f32.push_back(f[c * 512 + k]);
        d.s16.insert(d.s16.end(), i, i + 512 * s.channels);
    }
    d.tail.resize(NUE_XMA_TAIL_SAMPLES * s.channels);
    std::vector<float> t(d.tail.size());
    nue_xma_decoder_tail_f32(a, t.data());
    for (uint32_t k = 0; k < NUE_XMA_TAIL_SAMPLES; ++k) for (uint32_t c = 0; c < s.channels; ++c) d.tail[k * s.channels + c] = t[c * NUE_XMA_TAIL_SAMPLES + k];
    nue_xma_decoder_destroy(a); nue_xma_decoder_destroy(b);
    return d;
}

template <class F> double snr(const std::vector<float>& x, uint32_t ch, size_t from, size_t to, F signal) {
    double e = 0, p = 1e-30;
    for (size_t r = from; r < to; ++r) for (uint32_t c = 0; c < ch; ++c) { const double s = signal(c, int64_t(r)), d = x[r * ch + c] - s; e += d * d; p += s * s; }
    return 10 * std::log10(p / (e + 1e-30));
}

TEST_CASE(frames_give_the_signal_back) {
    for (const uint32_t rate : {24000u, 32000u, 44100u, 48000u})
        for (uint32_t ch = 1; ch <= 2; ++ch)
            for (uint32_t mode = 0; mode < 5; ++mode) {
                Options o; o.rate = rate; o.channels = ch; o.frames = 9; o.mid_side = mode & 1;
                o.layout = [mode](uint32_t f) { return mode < 4 ? mode : (f * 7 + 1) % 4; };
                const Stream s = encode(o, tone);
                const Decoded d = decode(s, rate);
                CHECK_EQ(d.bad, 0u);
                CHECK(snr(d.f32, ch, 512, 9 * 512, tone) > 55);
                for (size_t i = 0; i < d.f32.size(); ++i) if (std::abs(d.s16[i] - d.f32[i] * 32768.0f) > 0.501f) { CHECK(false); break; }
            }
}

TEST_CASE(frames_cross_packets) {
    Options o; o.channels = 2; o.frames = 12;
    const Stream s = encode(o, tone);
    uint32_t crossing = 0;
    for (size_t i = 0; i < s.frame_bit.size(); ++i) {
        const uint32_t p = s.frame_bit[i] / 16384, len = nue_xma_frame_length(&s.packets[p * 2048], 2048, s.frame_bit[i] % 16384);
        crossing += len == 0 || s.frame_bit[i] % 16384 + len > 16384;
    }
    CHECK(crossing >= 3);
}

TEST_CASE(tail_is_exact_after_a_short_subframe) {
    Options o; o.frames = 6; o.layout = [](uint32_t f) { return f >= 3 ? 2u : 0u; };
    const Stream longer = encode(o, tone);
    const Decoded d = decode(longer, 48000);
    Stream cut = longer;
    cut.frame_bit.resize(5);
    const Decoded e = decode(cut, 48000);
    for (uint32_t i = 0; i < 192; ++i) CHECK_NEAR(e.tail[i], d.f32[5 * 512 + i], 1e-6);
    CHECK(std::fabs(e.tail[NUE_XMA_TAIL_SAMPLES - 1]) < 0.01);
}

TEST_CASE(silent_and_loud_signals) {
    Options o; o.frames = 4;
    const Decoded z = decode(encode(o, [](uint32_t, int64_t) { return 0.0; }), 48000);
    CHECK_EQ(z.bad, 0u);
    for (const float v : z.f32) if (v != 0.0f) { CHECK(false); break; }
    const Decoded l = decode(encode(o, [](uint32_t, int64_t r) { return sine(500, 48000, 1.8, r); }), 48000);       // over full scale: s16 saturates
    CHECK_EQ(*std::max_element(l.s16.begin(), l.s16.end()), 32767);
    CHECK_EQ(*std::min_element(l.s16.begin(), l.s16.end()), -32768);
}

TEST_CASE(damaged_data_is_survived) {
    Options o; o.channels = 2; o.frames = 6; o.layout = [](uint32_t f) { return f % 4; };
    const Stream s = encode(o, tone);
    std::mt19937 rng(1);
    nue_xma_decoder d = nullptr;
    CHECK_EQ(nue_xma_decoder_create(48000, 2, &d), NUE_OK);
    uint32_t corrupt = 0;
    std::vector<uint8_t> payload(s.packets.begin() + 4, s.packets.end());
    float out[1024];
    for (uint32_t round = 0; round < 400; ++round) {
        std::vector<uint8_t> x = payload;
        const uint32_t hits = 1 + rng() % 20;
        for (uint32_t i = 0; i < hits; ++i) x[2 + rng() % 1500] ^= uint8_t(1 << (rng() % 8));     // the length of the first frame stays
        const nue_result r = nue_xma_decode_frame_f32(d, x.data(), x.size(), 0, out, nullptr);
        CHECK(r == NUE_OK || r == NUE_ERR_CORRUPT || r == NUE_ERR_END_OF_DATA);
        corrupt += r == NUE_ERR_CORRUPT;
        if (r == NUE_ERR_CORRUPT) for (const float v : out) if (!(std::fabs(v) < 1e6f)) { CHECK(false); break; }
    }
    CHECK(corrupt > 200);
    std::vector<uint8_t> noise(4100);
    for (uint32_t round = 0; round < 2000; ++round) {
        for (auto& v : noise) v = uint8_t(rng());
        const size_t size = rng() % noise.size();
        nue_xma_decode_frame_f32(d, noise.data(), size, rng() % 64, out, nullptr);
    }
    nue_xma_decoder_reset(d);
    nue_xma_frame f;
    CHECK_EQ(nue_xma_decode_frame_f32(d, payload.data(), 100, 0, out, &f), NUE_ERR_END_OF_DATA);
    CHECK(f.length_bits > 800);
    CHECK_EQ(nue_xma_decode_frame_f32(d, payload.data(), payload.size(), 0, out, &f), NUE_OK);
    CHECK_EQ(f.trim_start, 512u);
    nue_xma_decoder_destroy(d);
    CHECK_EQ(nue_xma_decoder_create(48000, 3, &d), NUE_ERR_INVALID_ARGUMENT);
}

// ---- files

struct Bytes {
    std::vector<uint8_t> v;
    void le(uint64_t x, uint32_t n) { for (uint32_t i = 0; i < n; ++i) v.push_back(uint8_t(x >> (8 * i))); }
    void be(uint32_t x) { for (int i = 3; i >= 0; --i) v.push_back(uint8_t(x >> (8 * i))); }
    void tag(const char* t) { v.insert(v.end(), t, t + 4); }
    void add(const std::vector<uint8_t>& x) { v.insert(v.end(), x.begin(), x.end()); }
};
std::vector<uint8_t> riff(const char* chunk, const Bytes& fmt, const std::vector<uint8_t>& data) {
    Bytes b;
    b.tag("RIFF"); b.le(4 + 8 + fmt.v.size() + 8 + data.size(), 4); b.tag("WAVE");
    b.tag(chunk); b.le(fmt.v.size(), 4); b.add(fmt.v);
    b.tag("data"); b.le(data.size(), 4); b.add(data);
    return b.v;
}
std::vector<uint8_t> xma1_file(const Stream& s, uint32_t loop_start_frame = 0, uint32_t loop_end_frame = 0, uint32_t subframes = 0) {
    Bytes f;
    f.le(0x165, 2); f.le(16, 2); f.le(0, 2); f.le(0, 2); f.le(1, 2); f.le(loop_end_frame ? 255 : 0, 1); f.le(3, 1);
    f.le(0, 4); f.le(48000, 4); f.le(loop_end_frame ? s.frame_bit[loop_start_frame] : 0, 4); f.le(loop_end_frame ? s.frame_bit[loop_end_frame] : 0, 4);
    f.le(subframes, 1); f.le(s.channels, 1); f.le(s.channels == 2 ? 3 : 1, 2);
    return riff("fmt ", f, s.packets);
}
std::vector<uint8_t> xma2_file(const std::vector<uint8_t>& data, uint32_t channels, uint32_t streams, uint32_t block, uint32_t loop_start = 0, uint32_t loop_length = 0) {
    Bytes f;
    f.le(0x166, 2); f.le(channels, 2); f.le(48000, 4); f.le(0, 4); f.le(2 * channels, 2); f.le(16, 2); f.le(34, 2);
    f.le(streams, 2); f.le(0, 4); f.le(0, 4); f.le(block, 4); f.le(0, 4); f.le(0, 4); f.le(loop_start, 4); f.le(loop_length, 4); f.le(loop_length ? 255 : 0, 1); f.le(4, 1); f.le(1, 2);
    return riff("fmt ", f, data);
}

struct Opened {
    nue_adec d = nullptr;
    nue_adec_info info{};
    std::vector<float> pcm;
    std::vector<uint8_t> file;                                     // a memory decoder does not copy it
    explicit Opened(std::vector<uint8_t> f) : file(std::move(f)) {
        CHECK_EQ(nue_adec_open_memory(file.data(), file.size(), &d), NUE_OK);
        read_all();
    }
    Opened() = default;
    ~Opened() { if (d) nue_adec_destroy(d); }
    Opened(const Opened&) = delete;
    Opened& operator=(const Opened&) = delete;
    void read_all() {
        if (!d) return;
        info.struct_size = sizeof(info);
        nue_adec_get_info(d, &info);
        pcm.resize(size_t(info.frame_count + 100) * info.spec.channels);
        uint32_t n = 0;
        nue_adec_read_f32(d, pcm.data(), uint32_t(info.frame_count + 100), &n);
        CHECK_EQ(uint64_t(n), info.frame_count);
        pcm.resize(size_t(n) * info.spec.channels);
    }
};
double sound(uint32_t c, int64_t i) { return tone(c, i + 576); }   // sample 0 of the file: trim_start + 64 on the decoder's time line

TEST_CASE(files_are_trimmed) {
    for (uint32_t ch = 1; ch <= 2; ++ch) {
        Options o; o.channels = ch; o.frames = 20; o.trim_end = 256;
        const Stream s = encode(o, tone);
        for (uint32_t kind = 0; kind < 3; ++kind) {
            std::vector<uint8_t> file;
            if (kind == 0) file = xma1_file(s);
            else if (kind == 1) file = xma2_file(s.packets, ch, 1, 0);
            else {
                Bytes c;                                           // the older "XMA2" chunk, big-endian
                c.le(3, 1); c.le(1, 1); c.le(0, 1); c.le(0, 1); c.be(0); c.be(0); c.be(48000); c.be(65536); c.be(0); c.be(0); c.be(1);
                c.le(ch, 1); c.le(0, 1); c.le(ch == 2 ? 3 : 1, 2);
                c.be(0);
                file = riff("XMA2", c, s.packets);
            }
            Opened f(file);
            CHECK_EQ(int(f.info.codec), int(kind == 0 ? NUE_ACODEC_XMA1 : NUE_ACODEC_XMA2));
            CHECK_EQ(f.info.spec.channels, ch);
            CHECK_EQ(f.info.spec.sample_rate, 48000u);
            CHECK_EQ(f.info.frame_count, uint64_t(20 * 512 + 128 - 512 - 256));
            CHECK(!f.info.has_loop);
            CHECK(snr(f.pcm, ch, 0, size_t(f.info.frame_count) - 192, sound) > 55);
            std::mt19937 rng(3);
            for (uint32_t i = 0; i < 40; ++i) {
                const uint32_t at = rng() % uint32_t(f.info.frame_count), n = 1 + rng() % 1500;
                std::vector<float> x(size_t(n) * ch);
                uint32_t got = 0;
                CHECK_EQ(nue_adec_seek(f.d, at), NUE_OK);
                nue_adec_read_f32(f.d, x.data(), n, &got);
                CHECK_EQ(got, std::min(n, uint32_t(f.info.frame_count) - at));
                CHECK(std::memcmp(x.data(), &f.pcm[size_t(at) * ch], size_t(got) * ch * 4) == 0);
            }
        }
    }
}

TEST_CASE(loop_points) {
    Options o; o.frames = 20; o.trim_end = 128; o.layout = [](uint32_t f) { return f == 0 || f == 4 || f >= 18 ? 2u : 0u; };
    const Stream s = encode(o, tone);
    Opened a(xma1_file(s, 0, 19, 0x23));                           // skip 3 subframes of frame 0, stop after subframe 2 of frame 19: the whole sound
    CHECK(a.info.has_loop);
    CHECK_EQ(a.info.loop_start, 0u);
    CHECK_EQ(a.info.loop_end, a.info.frame_count);
    Opened b(xma1_file(s, 4, 18, 0x31));
    CHECK_EQ(b.info.loop_start, uint64_t(4 * 512 + 128 - 384));
    CHECK_EQ(b.info.loop_end, uint64_t(19 * 512 - 384));
    Opened c(xma2_file(s.packets, 1, 1, 0, 384 + 1000, 4000));
    CHECK_EQ(c.info.loop_start, 1000u);
    CHECK_EQ(c.info.loop_end, 5000u);
    nue_adec_set_loop(c.d, 1);
    std::vector<float> x(9000);
    uint32_t n = 0;
    nue_adec_seek(c.d, 0);
    nue_adec_read_f32(c.d, x.data(), 9000, &n);
    CHECK_EQ(n, 9000u);
    CHECK(std::memcmp(&x[5000], &x[1000], 4000 * 4) == 0);
}

TEST_CASE(several_streams) {
    Options o; o.channels = 2; o.frames = 16; o.skip = 1;
    const Stream a = encode(o, tone);
    const Stream b = encode(o, [](uint32_t c, int64_t r) { return tone(c ^ 1, r); });
    const size_t n = std::max(a.packets.size(), b.packets.size()) / 2048;
    std::vector<uint8_t> data(n * 2 * 2048, 0);
    for (size_t p = 0; p < n; ++p)
        for (uint32_t k = 0; k < 2; ++k) {
            const auto& v = k ? b.packets : a.packets;
            uint8_t* d = &data[(2 * p + k) * 2048];
            if ((p + 1) * 2048 <= v.size()) std::memcpy(d, &v[p * 2048], 2048);
            else { d[0] = 3; d[1] = 0xff; d[2] = 0xf9; d[3] = 1; }     // no frame starts here, one packet to skip
        }
    Opened f(xma2_file(data, 4, 2, 0));
    CHECK_EQ(f.info.spec.channels, 4u);
    CHECK_EQ(f.info.frame_count, uint64_t(16 * 512 + 128 - 512));
    CHECK(snr(f.pcm, 4, 0, size_t(f.info.frame_count) - 256, [](uint32_t c, int64_t i) { return sound((c & 1) ^ (c >> 1), i); }) > 55);
}

TEST_CASE(raw_streams) {
    Options o; o.frames = 10;
    const Stream s = encode(o, tone);
    nue_adec_raw_desc r;
    std::memset(&r, 0, sizeof(r));
    r.struct_size = sizeof(r); r.codec = NUE_ACODEC_XMA2; r.channels = 1; r.sample_rate = 48000;
    Opened f;
    CHECK_EQ(nue_adec_open_raw_memory(s.packets.data(), s.packets.size(), &r, &f.d), NUE_OK);
    f.read_all();
    CHECK_EQ(f.info.frame_count, uint64_t(10 * 512 + 128 - 512));
    CHECK(snr(f.pcm, 1, 0, size_t(f.info.frame_count) - 256, sound) > 55);
    nue_adec none = nullptr;
    std::vector<uint8_t> junk(4096, 0xff);
    CHECK(nue_adec_open_raw_memory(junk.data(), junk.size(), &r, &none) != NUE_OK);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(frames_give_the_signal_back);
    RUN(frames_cross_packets);
    RUN(tail_is_exact_after_a_short_subframe);
    RUN(silent_and_loud_signals);
    RUN(damaged_data_is_survived);
    RUN(files_are_trimmed);
    RUN(loop_points);
    RUN(several_streams);
    RUN(raw_streams);
TEST_MAIN_END
