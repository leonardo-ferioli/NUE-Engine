// WMA 1 / WMA 2 in ASF files through nue_adec. Every stream is made here by wma_writer.hpp.
#include "nue/audio_codec.h"

#include "nue_test.h"
#include "wma_writer.hpp"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>
#include <thread>

using namespace wma_test;

// Reading must not allocate: every operator new is counted.
static std::atomic<uint64_t> g_news{0};
void* operator new(size_t n) { ++g_news; if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[](size_t n) { return operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }
void operator delete[](void* p, size_t) noexcept { std::free(p); }

namespace {

std::function<double(uint32_t, int64_t)> tones(uint32_t rate) {
    return [rate](uint32_t c, int64_t r) {
        const double t = double(r) / rate;
        return 0.35 * std::sin(2 * kPi * (c ? 611 : 440) * t) + 0.1 * std::sin(2 * kPi * (c ? 1300 : 2100) * t) * (1 + std::sin(t * 9));
    };
}

struct Opened {
    std::vector<uint8_t> data;
    nue_adec d = nullptr;
    nue_result r;
    nue_adec_info info{};
    uint64_t reads = 0, bytes = 0;
    explicit Opened(std::vector<uint8_t> file, bool source = false) : data(std::move(file)) {
        if (source) {
            nue_adec_source s{};
            s.struct_size = sizeof(s); s.userdata = this; s.size = data.size();
            s.read = [](void* u, uint64_t at, void* dst, size_t n, size_t* got) -> nue_result {
                Opened& o = *static_cast<Opened*>(u);
                *got = at < o.data.size() ? std::min<size_t>(n, o.data.size() - size_t(at)) : 0;
                std::memcpy(dst, o.data.data() + at, *got);
                ++o.reads; o.bytes += *got;
                return NUE_OK;
            };
            r = nue_adec_open_source(&s, &d);
        } else r = nue_adec_open_memory(data.data(), data.size(), &d);
        info.struct_size = sizeof(info);
        if (r == NUE_OK) nue_adec_get_info(d, &info);
    }
    Opened(const Opened&) = delete;
    ~Opened() { if (d) nue_adec_destroy(d); }
    std::vector<float> all(uint32_t step = 1000, uint32_t* corrupt = nullptr) {
        const uint32_t ch = info.spec.channels;
        std::vector<float> out;
        std::vector<float> buf(size_t(step) * ch);
        for (;;) {
            uint32_t got = 0;
            const nue_result e = nue_adec_read_f32(d, buf.data(), step, &got);
            if (e == NUE_ERR_CORRUPT && corrupt) ++*corrupt;
            out.insert(out.end(), buf.begin(), buf.begin() + size_t(got) * ch);
            if (got < step) return out;
        }
    }
};

// Sample 0 of the sound is at frame 2 of the decoder's time line.
double snr(const std::vector<float>& x, uint32_t ch, uint32_t frame, size_t from, size_t to, const std::function<double(uint32_t, int64_t)>& signal) {
    double e = 0, p = 1e-30;
    for (size_t r = from; r < to; ++r) for (uint32_t c = 0; c < ch; ++c) { const double s = signal(c, int64_t(r + 2 * frame)), d = x[r * ch + c] - s; e += d * d; p += s * s; }
    return 10 * std::log10(p / (e + 1e-30));
}

// Frames cut in many ways, down to 1 / 2^deep.
std::function<std::vector<uint32_t>(uint32_t)> mixed(uint32_t deep) {
    return [deep](uint32_t f) {
        if (f % 3 == 0) return std::vector<uint32_t>{0};
        std::vector<uint32_t> r;
        const uint32_t whole = 1u << deep;
        for (uint32_t at = 0, k = f; at < whole; ++k) {
            uint32_t s = deep - (k * 7 + 3) % (deep + 1);
            if (s == 0 || at + (whole >> s) > whole || at % (whole >> s)) s = deep;
            r.push_back(s); at += whole >> s;
        }
        return r;
    };
}

Options song(uint32_t frames = 24) { Options o; o.frames = frames; o.block_bytes = 3000; o.layout = mixed(4); return o; }
Options small(uint32_t frames = 40) { Options o; o.rate = 22050; o.bytes_per_second = 5000; o.block_bytes = 700; o.flags = 7; o.frames = frames; o.layout = mixed(1); return o; }

TEST_CASE(files_give_the_signal_back) {
    struct Case { uint32_t version, rate, channels, bytes_per_second, block, flags, deep; };
    static const Case cases[] = {
        {2, 44100, 2, 20002, 1500, 15, 4}, {2, 44100, 1, 20002, 900, 15, 4}, {2, 48000, 2, 24000, 1300, 7, 3}, {2, 32000, 2, 8000, 500, 3, 0}, {2, 22050, 2, 5000, 400, 7, 1},
        {2, 22050, 1, 2000, 250, 7, 1}, {2, 16000, 1, 8000, 250, 15, 2}, {2, 11025, 1, 1500, 150, 3, 0}, {2, 8000, 1, 1000, 150, 3, 0},
        {2, 44100, 2, 4000, 500, 6, 1}, {2, 16000, 2, 4000, 250, 2, 0},                     // envelope as line spectral pairs
        {2, 44100, 2, 20002, 3500, 1, 0}, {1, 44100, 1, 8000, 3000, 1, 0}, {1, 48000, 2, 24000, 8000, 1, 0},          // no bit reservoir
        {1, 44100, 2, 16000, 600, 3, 0}, {1, 32000, 1, 4000, 150, 3, 0},
    };
    for (const Case& c : cases)
        for (uint32_t ms = 0; ms < c.channels; ++ms) {
            Options o;
            o.version = c.version; o.rate = c.rate; o.channels = c.channels; o.bytes_per_second = c.bytes_per_second; o.block_bytes = c.block; o.flags = c.flags;
            o.mid_side = ms != 0; o.reuse_envelope = ms != 0; o.frames = 14; o.fill_every = ms ? 5 : 0;
            if (c.deep) o.layout = mixed(c.deep);
            const auto signal = tones(o.rate);
            const Stream s = encode(o, signal);
            CHECK(s.block_count() > 2);
            Opened f(asf(s));
            CHECK_EQ(f.r, NUE_OK);
            if (f.r != NUE_OK) continue;
            CHECK_EQ(int(f.info.codec), int(c.version == 1 ? NUE_ACODEC_WMA1 : NUE_ACODEC_WMA2));
            CHECK_EQ(f.info.spec.sample_rate, o.rate);
            CHECK_EQ(f.info.spec.channels, o.channels);
            CHECK_EQ(f.info.bitrate, o.bytes_per_second * 8);
            CHECK_EQ(f.info.frame_count, uint64_t(o.frames - 1) * s.frame_samples);
            uint32_t bad = 0;
            const std::vector<float> x = f.all(777, &bad);
            CHECK_EQ(bad, 0u);
            CHECK_EQ(x.size(), size_t(f.info.frame_count) * o.channels);
            const double q = snr(x, o.channels, s.frame_samples, 0, size_t(o.frames - 2) * s.frame_samples, signal);
            if (q < 30) printf("version %u rate %u channels %u flags %u ms %u: %.1f dB\n", c.version, c.rate, c.channels, c.flags, ms, q);
            CHECK(q > 30);
        }
}

TEST_CASE(every_kind_of_asf_payload) {
    const Options o = small();
    const Stream s = encode(o, tones(o.rate));
    Opened plain(asf(s));
    CHECK_EQ(plain.r, NUE_OK);
    const std::vector<float> x = plain.all();
    CHECK(x.size() > 1000);
    auto same = [&](const Stream& stream, const AsfOptions& a) {
        for (const bool source : {false, true}) {
            Opened f(asf(stream, a), source);
            CHECK_EQ(f.r, NUE_OK);
            if (f.r != NUE_OK) return;
            uint32_t bad = 0;
            const std::vector<float> y = f.all(1000, &bad);
            CHECK_EQ(bad, 0u);
            CHECK_EQ(f.info.frame_count * o.channels, y.size());
            CHECK(y == x);
        }
    };
    for (const auto mode : {AsfOptions::kSingle, AsfOptions::kSeveral, AsfOptions::kPieces})
        for (const auto times : {AsfOptions::kGood, AsfOptions::kNone})        // without times the file is scanned
            for (const bool other : {false, true}) {
                AsfOptions a; a.mode = mode; a.times = times; a.other_stream = other && mode == AsfOptions::kSeveral; a.stream = other ? 5 : 1;
                same(s, a);
            }
    // Small objects in the compressed form, and blocks interleaved against loss. Other block sizes give the same frames.
    Options c = o;
    c.block_bytes = 240;
    AsfOptions a;
    a.mode = AsfOptions::kCompressed; a.times = AsfOptions::kNone;
    const Stream tiny = encode(c, tones(o.rate));
    Opened first(asf(tiny));
    CHECK_EQ(first.r, NUE_OK);
    const std::vector<float> t = first.all();
    CHECK_EQ(t.size(), x.size());
    Opened packed(asf(tiny, a));
    CHECK_EQ(packed.r, NUE_OK);
    CHECK(packed.all() == t);
    a.mode = AsfOptions::kSpread; a.times = AsfOptions::kGood;
    Opened spread(asf(tiny, a));
    CHECK_EQ(spread.r, NUE_OK);
    const std::vector<float> u = spread.all();
    const uint32_t blocks = tiny.block_count() / 3 * 3;            // the writer drops what does not fill three blocks
    const size_t n = size_t((blocks < tiny.block_count() ? tiny.first_frame[blocks] : tiny.frames) - 2) * tiny.frame_samples * o.channels;
    CHECK(u.size() >= n && std::equal(u.begin(), u.begin() + n, t.begin()));
}

TEST_CASE(seek_is_exact) {
    for (const uint32_t which : {0u, 1u, 2u, 3u}) {
        Options o = which == 0 ? song(40) : small(120);
        AsfOptions a;
        if (which == 2) a.times = AsfOptions::kNone;
        if (which == 3) { o.flags = 5; o.block_bytes = 2500; }     // blocks of variable size without a reservoir: decoded from the start
        o.fill_every = 7;
        const Stream s = encode(o, tones(o.rate));
        CHECK(s.block_count() > 5);
        Opened f(asf(s, a), which != 1);
        CHECK_EQ(f.r, NUE_OK);
        if (f.r != NUE_OK) continue;
        const std::vector<float> x = f.all();
        const uint64_t total = f.info.frame_count;
        CHECK_EQ(x.size(), size_t(total) * o.channels);
        std::mt19937 rng(which + 1);
        std::vector<float> buf(5000 * o.channels);
        for (uint32_t i = 0; i < 120; ++i) {
            const uint64_t at = i == 0 ? 0 : i == 1 ? total - 1 : i == 2 ? total : i < 20 ? i * s.frame_samples - 1 + i % 3 : rng() % total;
            const uint32_t n = 1 + rng() % 5000;
            uint32_t got = 0;
            CHECK_EQ(nue_adec_seek(f.d, at), NUE_OK);
            CHECK_EQ(nue_adec_tell(f.d), at);
            const nue_result r = nue_adec_read_f32(f.d, buf.data(), n, &got);
            CHECK_EQ(r, at == total ? NUE_ERR_END_OF_DATA : NUE_OK);
            CHECK_EQ(uint64_t(got), std::min<uint64_t>(n, total - at));
            CHECK(!std::memcmp(buf.data(), &x[0] + at * o.channels, size_t(got) * o.channels * sizeof(float)));
        }
    }
}

TEST_CASE(loop_over_the_whole_song) {
    const Options o = small(30);
    Opened f(asf(encode(o, tones(o.rate))));
    CHECK_EQ(f.r, NUE_OK);
    const std::vector<float> x = f.all();
    const uint64_t total = f.info.frame_count;
    CHECK_EQ(nue_adec_seek(f.d, 0), NUE_OK);
    CHECK_EQ(nue_adec_set_loop_points(f.d, 0, total), NUE_OK);
    CHECK_EQ(nue_adec_set_loop(f.d, 1), NUE_OK);
    const std::vector<float> y = f.all(1234);
    CHECK_EQ(y.size(), 2 * x.size());
    CHECK(y.size() == 2 * x.size() && std::equal(x.begin(), x.end(), y.begin()) && std::equal(x.begin(), x.end(), y.begin() + x.size()));
}

TEST_CASE(reading_and_seeking_do_not_allocate) {
    const Options o = song(30);
    Opened f(asf(encode(o, tones(o.rate))), true);
    CHECK_EQ(f.r, NUE_OK);
    std::vector<float> buf(1000 * 2);
    uint32_t got = 0;
    CHECK_EQ(nue_adec_read_f32(f.d, buf.data(), 1000, &got), NUE_OK);
    const uint64_t before = g_news;
    for (uint32_t i = 0; i < 200; ++i) { if (i % 10 == 0) nue_adec_seek(f.d, (i * 7919u) % f.info.frame_count); nue_adec_read_f32(f.d, buf.data(), 1000, &got); }
    CHECK_EQ(g_news.load(), before);
}

TEST_CASE(opening_reads_little) {
    Options o;
    o.rate = 8000; o.channels = 1; o.bytes_per_second = 1000; o.flags = 1; o.block_bytes = 1500; o.frames = 300;
    const Stream s = encode(o, tones(o.rate));
    std::vector<uint8_t> file = asf(s);
    const size_t size = file.size();
    CHECK(size > 200000);
    Opened f(std::move(file), true);
    CHECK_EQ(f.r, NUE_OK);
    CHECK_EQ(f.info.frame_count, uint64_t(o.frames - 1) * s.frame_samples);
    CHECK(f.bytes < size);                                         // the windows of 64 KiB at both ends, not a pass over it
}

TEST_CASE(damage_is_silence_and_the_song_goes_on) {
    const Options o = song(100);
    const auto signal = tones(o.rate);
    const Stream s = encode(o, signal);
    const std::vector<uint8_t> good = asf(s);
    const uint32_t packet = 14 + 17 + o.block_bytes + 9;
    const size_t data = good.size() - size_t(s.block_count()) * packet;
    const uint32_t early = 2;
    for (const uint32_t hit : {early, s.block_count() / 2}) for (const uint32_t kind : {0u, 1u}) {
        std::vector<uint8_t> file = good;
        uint8_t* p = &file[data + size_t(hit) * packet];
        if (kind == 0) std::memset(p + 31 + 600, 0xFF, 900);       // part of the bits
        else std::memset(p, 0xFF, packet);                         // the packet is not there at all
        Opened f(file);
        CHECK_EQ(f.r, NUE_OK);
        uint32_t bad = 0;
        const std::vector<float> x = f.all(500, &bad);
        CHECK(bad > 0);
        CHECK_EQ(x.size(), size_t(f.info.frame_count) * 2);        // nothing moves in time
        const size_t from = size_t(s.first_frame[hit] - 3) * s.frame_samples, to = size_t(s.first_frame[hit + 2]) * s.frame_samples;
        CHECK(snr(x, 2, s.frame_samples, 0, from, signal) > 30);
        CHECK(snr(x, 2, s.frame_samples, to, size_t(o.frames - 2) * s.frame_samples, signal) > 30);
        float top = 0;
        for (const float v : x) top = std::max(top, std::fabs(v));
        CHECK(kind == 0 || top < 1.0f);
        if (kind == 1) {
            const size_t mid = size_t(s.first_frame[hit]) * s.frame_samples;
            for (size_t i = mid * 2; i < (mid + 500) * 2; ++i) if (x[i] != 0.0f) { CHECK(false); break; }
        }
    }
}

TEST_CASE(a_stream_goes_on_after_damage) {
    const Options o = song(60);
    const Stream s = encode(o, tones(o.rate));
    std::vector<uint8_t> file = asf(s);
    const uint32_t packet = 14 + 17 + o.block_bytes + 9;
    std::memset(&file[file.size() - size_t(s.block_count() - s.block_count() / 2) * packet], 0xFF, packet);
    Opened f(file);
    CHECK_EQ(f.r, NUE_OK);
    if (f.r != NUE_OK) return;
    const uint64_t total = f.info.frame_count;
    nue_adec_stream stream = nullptr;
    CHECK_EQ(nue_adec_stream_create(f.d, 0, &stream), NUE_OK);
    f.d = nullptr;                                                 // the stream has it now
    std::vector<float> buf(512 * 2);
    uint64_t pulled = 0;
    for (uint32_t i = 0; i < 20000; ++i) {
        const uint32_t n = nue_adec_stream_pull_f32(stream, buf.data(), 512);
        pulled += n;
        if (n == 0) break;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
    CHECK(pulled >= total && pulled <= total + nue_adec_stream_underruns(stream) * 512);
    nue_adec_stream_destroy(stream);
}

TEST_CASE(garbage_never_crashes) {
    std::mt19937 rng(5);
    for (const uint32_t which : {0u, 1u, 2u}) {
        Options o = which == 0 ? song(20) : small(40);
        if (which == 2) { o.version = 1; o.bytes_per_second = 2000; o.layout = [](uint32_t) { return std::vector<uint32_t>{0}; }; o.flags = 2; }
        AsfOptions a;
        a.mode = which == 1 ? AsfOptions::kPieces : AsfOptions::kSingle;
        const std::vector<uint8_t> good = asf(encode(o, tones(o.rate)), a);
        for (uint32_t i = 0; i < 150; ++i) {
            std::vector<uint8_t> bad = good;
            const uint32_t hits = 1 + rng() % 60, from = i % 3 ? 400 : 0;
            for (uint32_t k = 0; k < hits; ++k) bad[from + rng() % (bad.size() - from)] = uint8_t(rng());
            if (i % 5 == 0) bad.resize(rng() % bad.size());
            if (bad.empty()) continue;
            Opened f(std::move(bad), i & 1);
            if (f.r != NUE_OK) continue;
            CHECK(f.info.spec.channels >= 1 && f.info.spec.channels <= 2);
            std::vector<float> buf(4096 * 2);
            uint32_t got = 0;
            for (uint32_t k = 0; k < 40; ++k) {
                if (k % 8 == 7) nue_adec_seek(f.d, rng() % (f.info.frame_count + 1));
                nue_adec_read_f32(f.d, buf.data(), 4096, &got);
                for (uint32_t z = 0; z < got * f.info.spec.channels; ++z) if (!std::isfinite(buf[z])) { CHECK(false); return; }
            }
        }
    }
}

TEST_CASE(silent_and_uncoded_blocks) {
    for (const bool ms : {false, true}) {
        Options o = song(20);
        o.block_bytes = 2500; o.flags = 1;
        o.mid_side = ms;
        o.layout = [](uint32_t) { return std::vector<uint32_t>{0}; };
        o.coded = [ms](uint32_t f, uint32_t c) { return ms ? c == 0 : f >= 8 && c == 1; };        // side never sent; left never, right from frame 8 on
        const auto signal = tones(o.rate);
        const Stream s = encode(o, signal);
        Opened f(asf(s));
        CHECK_EQ(f.r, NUE_OK);
        if (f.r != NUE_OK) continue;
        const std::vector<float> x = f.all();
        if (ms) {
            CHECK(snr(x, 2, 2048, 0, 18 * 2048, [&](uint32_t, int64_t r) { return (signal(0, r) + signal(1, r)) / 2; }) > 30);
        } else {
            CHECK(snr(x, 2, 2048, 8 * 2048, 18 * 2048, [&](uint32_t c, int64_t r) { return c ? signal(1, r) : 0.0; }) > 30);
            bool zero = true;
            for (size_t i = 0; i < 5 * 2048 * 2; ++i) zero = zero && x[i] == 0.0f;
            CHECK(zero);
        }
    }
}

TEST_CASE(noise_bands_have_the_level_that_was_sent) {
    Options o;
    o.rate = 22050; o.channels = 1; o.bytes_per_second = 1500; o.block_bytes = 300; o.flags = 1; o.frames = 60; o.slope = 0; o.noise_gain = 80; o.gain = 60;
    const Stream s = encode(o, [](uint32_t, int64_t) { return 0.0; });
    Opened f(asf(s));
    CHECK_EQ(f.r, NUE_OK);
    if (f.r != NUE_OK) return;
    const std::vector<float> x = f.all();
    double p = 0;
    for (size_t i = 4096; i < x.size() - 4096; ++i) p += double(x[i]) * x[i];
    p /= double(x.size() - 8192);
    // coefficients of 10^(80/20) from 0.6 to 0.91 of the band; the transform scales by 2 / 1024
    const double expected = 2.0 / (1024.0 * 1024.0) * (1024 * (0.91 - 0.6)) * std::pow(10.0, 8.0) / (32768.0 * 32768.0);
    CHECK(std::fabs(10 * std::log10(p / expected)) < 0.5);
}

TEST_CASE(what_is_not_supported_is_rejected) {
    const Stream s = encode(small(20), tones(22050));
    AsfOptions a;
    a.encrypted = true;
    CHECK_EQ(Opened(asf(s, a)).r, NUE_ERR_UNSUPPORTED);
    a.encrypted = false;
    for (const uint32_t tag : {0x0162u, 0x0163u, 0x000Au, 0x0001u}) { a.tag = tag; CHECK_EQ(Opened(asf(s, a)).r, NUE_ERR_UNSUPPORTED); }
    CHECK(!std::strcmp(nue_acodec_name(NUE_ACODEC_WMA1), "wma1") && !std::strcmp(nue_acodec_name(NUE_ACODEC_WMA2), "wma2"));
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(files_give_the_signal_back);
    RUN(every_kind_of_asf_payload);
    RUN(seek_is_exact);
    RUN(loop_over_the_whole_song);
    RUN(reading_and_seeking_do_not_allocate);
    RUN(opening_reads_little);
    RUN(damage_is_silence_and_the_song_goes_on);
    RUN(a_stream_goes_on_after_damage);
    RUN(garbage_never_crashes);
    RUN(silent_and_uncoded_blocks);
    RUN(noise_bands_have_the_level_that_was_sent);
    RUN(what_is_not_supported_is_rejected);
TEST_MAIN_END
