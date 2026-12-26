// The XMA unit driven like the console's audio library drives the hardware: contexts and buffers in big-endian "guest" memory, registers, a game that consumes the ring.
// Streams come from xma_writer.hpp; the expected samples from the frame decoder (tests/audio/test_xma.cpp checks that one).
#include "nue_legacy/x360/xma_unit.hpp"

#include "nue_test.h"
#include "xma_writer.hpp"

#include <atomic>
#include <chrono>
#include <random>
#include <thread>

using nue::legacy::x360::XmaUnit;
using namespace xma_test;

namespace {

constexpr uint32_t kArray = 0x1000, kStride = 0x80000, kFirst = 0x100000;      // per context: two input buffers and a ring

uint32_t be(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

// Guest memory plus what a voice does with its context.
struct Game {
    std::vector<uint8_t> mem;
    std::unique_ptr<XmaUnit> unit;
    explicit Game(uint32_t contexts = 1) : mem(kFirst + size_t(kStride) * contexts) {
        XmaUnit::Desc d;
        d.physical = mem.data(); d.physical_bytes = mem.size(); d.context_count = contexts;
        unit = XmaUnit::create(d);
        CHECK(unit != nullptr);
        unit->write_register(XmaUnit::kRegContextArray, __builtin_bswap32(kArray));                  // stwbrx
    }
    uint8_t* word(uint32_t i, uint32_t w) { return &mem[kArray + i * 64 + w * 4]; }
    uint32_t get(uint32_t i, uint32_t w) { return __builtin_bswap32(__atomic_load_n(reinterpret_cast<uint32_t*>(word(i, w)), __ATOMIC_ACQUIRE)); }
    void set(uint32_t i, uint32_t w, uint32_t v) { __atomic_store_n(reinterpret_cast<uint32_t*>(word(i, w)), __builtin_bswap32(v), __ATOMIC_RELEASE); }
    uint32_t input(uint32_t i, uint32_t b) const { return kFirst + i * kStride + b * 0x30000; }
    uint32_t ring(uint32_t i) const { return kFirst + i * kStride + 0x70000; }
    void reg(uint32_t base, uint32_t i) { unit->write_register(base + i / 32 * 4, __builtin_bswap32(1u << (i % 32))); }     // stwbrx
    void kick(uint32_t i) { reg(XmaUnit::kRegKick, i); }
    void lock(uint32_t i) { reg(XmaUnit::kRegLock, i); }
    void clear(uint32_t i) { reg(XmaUnit::kRegClear, i); }
};

struct Voice {
    Game* g;
    uint32_t i, blocks, channels;
    const Stream* s;
    uint32_t next = 0;                                             // packet
    std::vector<int16_t> out;

    void start(uint32_t rate_code = 3) {
        g->clear(i);
        for (uint32_t w = 0; w < 16; ++w) g->set(i, w, 0);
        g->set(i, 0, blocks << 22);
        g->set(i, 1, 1u << 31 | (channels - 1) << 29 | rate_code << 27);
        g->set(i, 5, g->input(i, 0)); g->set(i, 6, g->input(i, 1)); g->set(i, 7, g->ring(i));
    }
    uint32_t left() const { return uint32_t(s->packets.size() / 2048) - next; }
    // Fills a free input buffer with the locked context, as XMAPlaybackSubmitData does.
    bool submit(uint32_t packets) {
        const uint32_t w0 = g->get(i, 0), valid = (w0 >> 20) & 3;
        if (left() == 0 || valid == 3) return false;
        g->lock(i);
        uint32_t b = g->get(i, 4) >> 31;
        if ((g->get(i, 0) >> (20 + b)) & 1) b ^= 1;
        packets = std::min(packets, left());
        std::memcpy(&g->mem[g->input(i, b)], &s->packets[next * 2048], packets * 2048);
        if (((g->get(i, 0) >> 20) & 3) == 0) {
            nue_xma_packet h;
            nue_xma_parse_packet(&s->packets[next * 2048], &h);
            g->set(i, 2, (g->get(i, 2) & 0xfc000000u) | h.first_frame_bit);
        }
        next += packets;
        g->set(i, b, (g->get(i, b) & ~0xfffu) | packets);
        g->set(i, 0, g->get(i, 0) | 1u << (20 + b));
        g->kick(i);
        return true;
    }
    uint32_t available() {
        const uint32_t w = g->get(i, 0) >> 27, r = g->get(i, 9) & 31;
        return g->get(i, 1) >> 31 ? (w + blocks - r) % blocks : blocks;
    }
    void consume(uint32_t n, bool locked = true) {
        uint32_t r = g->get(i, 9) & 31;
        for (uint32_t k = 0; k < n; ++k, r = (r + 1) % blocks)
            for (uint32_t x = 0; x < 128; ++x) { const uint8_t* p = &g->mem[g->ring(i) + r * 256 + x * 2]; out.push_back(int16_t(p[0] << 8 | p[1])); }
        if (n == 0) return;
        if (locked) g->lock(i);
        g->set(i, 9, (g->get(i, 9) & ~31u) | r);
        __atomic_fetch_or(reinterpret_cast<uint32_t*>(g->word(i, 1)), __builtin_bswap32(1u << 31), __ATOMIC_SEQ_CST);
        if (locked) g->kick(i);
    }
};

// All samples on the decoder's time line, the tail included.
std::vector<int16_t> reference(const Stream& s) {
    std::vector<uint8_t> payload;
    for (size_t p = 0; p < s.packets.size(); p += 2048) payload.insert(payload.end(), s.packets.begin() + p + 4, s.packets.begin() + p + 2048);
    nue_xma_decoder d = nullptr;
    nue_xma_decoder_create(48000, s.channels, &d);
    std::vector<int16_t> r((size_t(s.frames) * 512 + 256) * s.channels);
    for (uint32_t f = 0; f < s.frames; ++f)
        CHECK_EQ(nue_xma_decode_frame_s16(d, payload.data(), payload.size(), uint64_t(s.frame_bit[f] / 16384) * 2044 * 8 + s.frame_bit[f] % 16384 - 32,
                                          &r[size_t(f) * 512 * s.channels], nullptr), NUE_OK);
    nue_xma_decoder_tail_s16(d, &r[size_t(s.frames) * 512 * s.channels]);
    nue_xma_decoder_destroy(d);
    return r;
}
std::vector<int16_t> part(const std::vector<int16_t>& r, uint32_t ch, size_t from, size_t to) { return {r.begin() + from * ch, r.begin() + to * ch}; }

Stream make(uint32_t ch, uint32_t frames, uint32_t trim_end = 128, uint32_t seed = 0) {
    Options o; o.channels = ch; o.frames = frames; o.trim_end = trim_end;
    o.layout = [frames](uint32_t f) { return f < 2 || f == 5 || f == 6 || f + 1 >= frames || f == 9 ? 2u : f % 3 == 1 ? 1u : 0u; };
    return encode(o, [seed](uint32_t c, int64_t r) { return sine(300 + 170 * c + 90 * seed, 48000, 0.3, r) + sine(5000, 48000, 0.1, r); });
}

void run(Voice& v, uint32_t packets, std::mt19937& rng) {
    for (uint32_t idle = 0; idle < 3;) {
        bool any = v.g->unit->work();
        const uint32_t n = v.available() / v.channels;
        if (n) { v.consume((1 + rng() % n) * v.channels); any = true; }
        while (v.submit(packets ? packets : 1 + rng() % 3)) any = true;
        idle = any ? 0 : idle + 1;
    }
}

TEST_CASE(whole_buffer_and_small_pieces) {
    std::mt19937 rng(7);
    for (uint32_t ch = 1; ch <= 2; ++ch)
        for (const uint32_t trim_end : {0u, 128u}) {
            const Stream s = make(ch, 24, trim_end);
            const std::vector<int16_t> want = part(reference(s), ch, 192, 192 + 24 * 512);
            Game g;
            for (uint32_t round = 0; round < 12; ++round) {
                Voice v{&g, 0, round % 4 == 0 ? 30u : ch * uint32_t(1 + rng() % 8), ch, &s};
                v.start();
                v.submit(round % 3 == 0 ? 60 : 1);
                run(v, round % 3 == 0 ? 60 : round % 3 == 1 ? 1 : 0, rng);
                CHECK_EQ(v.out.size(), want.size());
                CHECK(v.out == want);
                CHECK_EQ((g.get(0, 0) >> 20) & 3, 0u);             // both inputs given back
            }
            CHECK_EQ(g.unit->stats().corrupt_frames, 0u);
        }
}

TEST_CASE(loops_are_seamless) {
    std::mt19937 rng(9);
    const uint32_t frames = 16;
    for (uint32_t ch = 1; ch <= 2; ++ch) {
        const Stream s = make(ch, frames);
        const std::vector<int16_t> r = reference(s);
        for (const uint32_t count : {1u, 4u})
            for (const uint32_t skip : {3u, 4u}) {
                const uint32_t start = 5, end = 9, last = 1;
                Game g;
                Voice v{&g, 0, 8, ch, &s};
                v.start();
                g.set(0, 0, g.get(0, 0) | count << 12);
                g.set(0, 1, g.get(0, 1) | last << 12 | skip << 17);
                g.set(0, 3, s.frame_bit[start]); g.set(0, 4, s.frame_bit[end]);
                v.submit(60);
                run(v, 60, rng);
                const size_t from = 192 + start * 512 + skip * 128, to = 192 + end * 512 + (last + 1) * 128;
                std::vector<int16_t> want = part(r, ch, 192, to);
                for (uint32_t k = 0; k < count; ++k) { const auto x = part(r, ch, from, to); want.insert(want.end(), x.begin(), x.end()); }
                const auto x = part(r, ch, to, 192 + frames * 512);
                want.insert(want.end(), x.begin(), x.end());
                CHECK_EQ(v.out.size(), want.size());
                CHECK(v.out == want);
                CHECK_EQ((g.get(0, 0) >> 12) & 255, 0u);
                CHECK_EQ(g.unit->stats().loops, uint64_t(count));
            }
    }
    const Stream s = make(1, frames);                              // 255: until the game stops it
    Game g;
    Voice v{&g, 0, 16, 1, &s};
    v.start();
    g.set(0, 0, g.get(0, 0) | 255u << 12);
    g.set(0, 1, g.get(0, 1) | 3u << 12 | 3u << 17);
    g.set(0, 3, s.frame_bit[0]); g.set(0, 4, s.frame_bit[frames - 1]);
    v.submit(60);
    while (v.out.size() < 100000) { g.unit->work(); v.consume(v.available()); }
    CHECK_EQ((g.get(0, 0) >> 12) & 255, 255u);
    CHECK((g.get(0, 0) >> 20) & 1);
    const size_t period = (frames - 1) * 512 + 512 - 384;
    for (size_t k = 384 + period; k + period < v.out.size(); ++k) if (v.out[k] != v.out[k - period]) { CHECK(false); break; }
}

TEST_CASE(full_ring_and_registers) {
    const Stream s = make(1, 12);
    Game g(320);
    CHECK_EQ(__builtin_bswap32(g.unit->read_register(XmaUnit::kRegContextArray)), kArray);          // lwbrx
    CHECK(!g.unit->write_register(0x7FEA0000, 1));
    Voice v{&g, 319, 6, 1, &s};                                    // the last bit of the last group
    v.start();
    v.submit(60);
    while (g.unit->work()) {}
    CHECK_EQ(g.get(319, 1) >> 31, 0u);                             // full: offsets equal, output not valid
    CHECK_EQ(g.get(319, 0) >> 27, g.get(319, 9) & 31);
    CHECK_EQ(v.available(), 6u);
    CHECK(!g.unit->work());
    v.consume(2);
    CHECK(g.unit->work());
    CHECK_EQ(v.available(), 6u);
    g.clear(319);
    CHECK_EQ(g.get(319, 0) >> 27, 0u);
    CHECK_EQ((g.get(319, 0) >> 20) & 3, 0u);
    CHECK_EQ((g.get(319, 0) >> 22) & 31, 6u);
    CHECK_EQ(g.get(319, 7), g.ring(319));
    CHECK(!g.unit->work());
}

TEST_CASE(a_locked_context_is_left_alone) {
    const Stream s = make(1, 12);
    Game g;
    Voice v{&g, 0, 30, 1, &s};
    v.start();
    v.submit(60);
    g.unit->work();
    g.lock(0);
    const std::vector<uint8_t> before(g.mem.begin() + kArray, g.mem.begin() + kArray + 64);
    CHECK(!g.unit->work());
    CHECK(std::equal(before.begin(), before.end(), g.mem.begin() + kArray));
    // the game moves the position: frame 5, two subframes in
    v.consume(v.available());
    g.lock(0);
    g.set(0, 2, s.frame_bit[5]);
    g.set(0, 1, (g.get(0, 1) & ~(7u << 24)) | 2u << 24);
    g.kick(0);
    v.out.clear();
    std::mt19937 rng(1);
    run(v, 60, rng);
    const std::vector<int16_t> r = reference(s);
    const std::vector<int16_t> want = part(r, 1, 192 + 5 * 512 + 256, 192 + 12 * 512);
    CHECK_EQ(v.out.size(), want.size());
    CHECK(v.out == want);
}

TEST_CASE(only_contexts_that_play_have_memory) {
    const Stream s = make(2, 6);
    const std::vector<int16_t> want = part(reference(s), 2, 192, 192 + 6 * 512);
    std::mt19937 rng(3);
    Game g(40);
    CHECK_EQ(g.unit->stats().voices, 0u);
    for (uint32_t round = 0; round < 40; ++round) {                // one after the other: the memory goes from context to context
        Voice v{&g, round, 8, 2, &s};
        v.start();
        v.submit(60);
        run(v, 60, rng);
        CHECK(v.out == want);
        g.clear(round);
    }
    CHECK_EQ(g.unit->stats().voices, 1u);
    std::vector<Voice> v;
    for (uint32_t i = 0; i < 5; ++i) { v.push_back({&g, i, 8, 2, &s}); v[i].start(); v[i].submit(60); }
    while (g.unit->work()) {}
    CHECK_EQ(g.unit->stats().voices, 5u);
    for (Voice& x : v) { run(x, 60, rng); CHECK(x.out == want); }
}

// Kicks of contexts with enough in the ring wait for one that is in a hurry, and are not forgotten.
TEST_CASE(a_full_ring_does_not_wake_the_thread) {
    const Stream s = make(1, 20);
    Game g(2);
    Voice a{&g, 0, 8, 1, &s}, b{&g, 1, 8, 1, &s};
    for (Voice* v : {&a, &b}) { v->start(); v->submit(60); }
    CHECK(g.unit->wait(0));                                        // new contexts
    while (g.unit->work()) {}
    CHECK(!g.unit->wait(0));
    CHECK_EQ(a.available(), 8u);
    g.unit->work();                                                // the look around after a timeout: nothing to do
    const auto kick = [&](Voice& v, uint32_t n) { v.consume(n); };
    kick(a, 1); kick(b, 1);                                        // 7 of 8 left
    CHECK(!g.unit->wait(0));
    g.unit->work();                                                // timed out: more than half a ring is not worth the work
    CHECK_EQ(a.available(), 7u);
    kick(a, 4);                                                    // 3 left: now
    CHECK(g.unit->wait(0));
    while (g.unit->work()) {}
    CHECK_EQ(a.available(), 8u);
    CHECK_EQ(b.available(), 8u);                                   // in the same go
}

TEST_CASE(nonsense_is_survived) {
    Game g(4);
    std::mt19937 rng(11);
    const Stream s = make(2, 8);
    std::memcpy(&g.mem[g.input(0, 0)], s.packets.data(), s.packets.size());
    for (uint32_t round = 0; round < 3000; ++round) {
        for (uint32_t i = 0; i < 4; ++i) {
            g.lock(i);
            for (uint32_t w = 0; w < 10; ++w) g.set(i, w, rng());
            if (rng() & 1) { g.set(i, 5, g.input(0, 0)); g.set(i, 6, g.input(0, 0)); g.set(i, 2, rng() % 60000); }
            if (rng() & 1) g.set(i, 0, 0x00300000u | (1 + rng() % 40) | (rng() % 32) << 22 | (rng() & 0xff) << 12);
            g.set(i, 7, g.ring(i));                                // the ring stays in our memory: the test wants to survive too
            g.kick(i);
        }
        for (uint32_t k = 0; k < 4; ++k) g.unit->work();
    }
    for (uint32_t i = 0; i < 4; ++i) g.lock(i);
    std::memcpy(&g.mem[g.input(0, 0)], s.packets.data(), s.packets.size());
    Voice v{&g, 0, 8, 2, &s};
    v.start();
    v.submit(60);
    run(v, 60, rng);
    CHECK(v.out == part(reference(s), 2, 192, 192 + 8 * 512));
}

TEST_CASE(a_worker_thread_and_a_game_thread) {
    constexpr uint32_t kVoices = 12;
    Game g(kVoices);
    std::atomic<bool> stop{false};
    std::thread worker([&] { while (!stop) if (!g.unit->work()) g.unit->wait(1); });
    std::vector<Stream> streams;
    std::vector<std::vector<int16_t>> want;
    for (uint32_t i = 0; i < kVoices; ++i) {
        streams.push_back(make(1 + i % 2, 20, i % 3 ? 128 : 256, i));
        want.push_back(part(reference(streams[i]), 1 + i % 2, 192, 192 + 20 * 512));
    }
    std::mt19937 rng(13);
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    for (uint32_t round = 0; round < 8; ++round) {
        std::vector<Voice> v;
        for (uint32_t i = 0; i < kVoices; ++i) v.push_back({&g, i, (1 + i % 2) * uint32_t(2 + rng() % 6), 1 + i % 2, &streams[i]});
        for (Voice& x : v) { x.start(); x.submit(2); }
        for (uint32_t left = kVoices; left && std::chrono::steady_clock::now() < limit;) {
            left = 0;
            for (uint32_t i = 0; i < kVoices; ++i) {
                if (rng() % 16 == 0) { g.lock(i); g.kick(i); }
                while (v[i].submit(2)) {}
                v[i].consume(v[i].available() / v[i].channels * v[i].channels, round & 1);
                left += v[i].out.size() < want[i].size();
            }
            std::this_thread::yield();
        }
        for (uint32_t i = 0; i < kVoices; ++i) {
            CHECK_EQ(v[i].out.size(), want[i].size());
            // a starved unit plays the tail of the last frame instead of waiting (see decode()): allowed here, the scheduler decides
            size_t different = 0;
            for (size_t k = 0; k < std::min(v[i].out.size(), want[i].size()); ++k) different += v[i].out[k] != want[i][k];
            CHECK(different * 10 < want[i].size());
        }
    }
    stop = true;
    g.unit->wake();
    worker.join();
    CHECK_EQ(g.unit->stats().corrupt_frames, 0u);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(whole_buffer_and_small_pieces);
    RUN(loops_are_seamless);
    RUN(full_ring_and_registers);
    RUN(a_locked_context_is_left_alone);
    RUN(only_contexts_that_play_have_memory);
    RUN(a_full_ring_does_not_wake_the_thread);
    RUN(nonsense_is_survived);
    RUN(a_worker_thread_and_a_game_thread);
TEST_MAIN_END
