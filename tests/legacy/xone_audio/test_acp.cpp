// The audio processor driven the way a title's sound library drives it: contexts, flowgraphs of 128 samples, two buffers of XMA per sound, DMA rings that it empties.
// The sounds are made here (tests/audio/xma_writer.hpp).
#include "guest.hpp"
#include "nue_legacy/xone/com.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_legacy/xone_audio/audio.hpp"
#include "nue_test.h"
#include "xma_writer.hpp"

#include "acp/contexts.hpp"
#include "acp/messages.hpp"
#include "acp/resampler.hpp"
#include "apu/heap.hpp"

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
using namespace nue::legacy::xone;
using namespace nue::legacy::xone::audio;

namespace {
template <class R, class... A> R call(const char* name, A... a) { return call_guest<R>(current(), resolve_import("acphal.dll", name, 0), a...); }

struct Title {
    acp::Allocation contexts{};
    void* hal = nullptr;
    uint64_t next = 0, done = 0;
    uint32_t graphs = 0, src_blocked = 0, dma_blocked = 0, errors = 0;
    uint64_t* list = nullptr;
    Title() {
        contexts.count[acp::kSrc] = contexts.count[acp::kXma] = 64;
        contexts.count[acp::kDma] = 128;
        CHECK_EQ(call<HResult>("AcpHalAllocateShapeContexts", &contexts), S_Ok);
        CHECK_EQ(call<HResult>("AcpHalCreate", &hal), S_Ok);
        CHECK_EQ(call_method<HResult>(current(), hal, 0, 0x400u, 0x400u), S_Ok);
        const uint32_t all = 0xFE;
        CHECK_EQ(submit(2, 0, &all), S_Ok);
        list = alloc<uint64_t>(0x3000, 4);
    }
    ~Title() {
        CHECK_EQ(call_method<HResult>(current(), hal, 1), S_Ok);
        call<void>("ApuFree", list);
        CHECK_EQ(call_method<uint32_t>(current(), hal, 5), 0u);
        CHECK_EQ(call<HResult>("AcpHalReleaseShapeContexts"), S_Ok);
    }
    template <class T> static T* alloc(uint32_t bytes, uint32_t alignment) { void* p = nullptr; CHECK_EQ(call<HResult>("ApuAlloc", &p, nullptr, bytes, alignment, 1u), S_Ok); return static_cast<T*>(p); }
    static uint32_t map(const void* p) { return call<uint32_t>("ApuMapVirtualAddress", p); }
    HResult submit(uint32_t command, uint64_t id, const void* data) { return call_method<HResult>(current(), hal, 2, command, id, ~0u, data, 0u); }
    uint64_t order(uint32_t command, uint32_t a, uint32_t b = 0) { const uint32_t data[6] = {a, b}; CHECK_EQ(submit(command, ++next, data), S_Ok); return next; }
    void poll() {
        acp::Message m;
        while (call_method<uint8_t>(current(), hal, 3, &m)) {
            if (m.type == 0x10) { CHECK_EQ(m.id, done + 1); done = m.id; }
            else if (m.type == 2) ++graphs;
            else if (m.type == 4) ++src_blocked;
            else if (m.type == 8) ++dma_blocked;
            else ++errors;
            CHECK_EQ(m.dropped, 0u);
        }
    }
    void wait(uint64_t id) { const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10); while (done < id && std::chrono::steady_clock::now() < end) { poll(); std::this_thread::yield(); } CHECK(done >= id); }
    void run(uint32_t commands, uint32_t times) {
        const uint32_t want = graphs + times, data[4] = {commands, map(list)};
        for (uint32_t i = 0; i < times; ++i) CHECK_EQ(submit(1, 0, data), S_Ok);
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (graphs != want && std::chrono::steady_clock::now() < end) { poll(); std::this_thread::yield(); }
        CHECK_EQ(graphs, want);
    }
    acp::SrcContext& src(uint32_t i) { return static_cast<acp::SrcContext*>(contexts.array[acp::kSrc])[i]; }
    acp::DmaContext& dma(uint32_t i) { return static_cast<acp::DmaContext*>(contexts.array[acp::kDma])[i]; }
    acp::XmaContext& xma(uint32_t i) { return static_cast<acp::XmaContext*>(contexts.array[acp::kXma])[i]; }
};

struct Voice {
    static constexpr uint32_t kPackets = 2;                 // per input buffer
    Title& t;
    const uint32_t i, channels;
    const xma_test::Stream& sound;
    uint8_t *input, *ring;
    float* pcm;
    uint32_t next = 0, turn = 0;
    uint64_t asked[2] = {}, taken[2] = {};
    std::vector<float> out[2];
    Voice(Title& title, uint32_t index, const xma_test::Stream& s, float ratio) : t(title), i(index), channels(s.channels), sound(s) {
        input = Title::alloc<uint8_t>(2 * kPackets * 2048, 0x800);
        ring = Title::alloc<uint8_t>(0x1F00, 0x100);
        pcm = Title::alloc<float>(channels * 2048, 0x200);
        fill(0); fill(1);
        uint32_t* x = t.xma(i).word;
        std::memset(x, 0, 64);
        x[0] = kPackets | 0x300000 | 0x7C00000; x[1] = kPackets | 0x80000000 | 3u << 27 | (channels - 1) << 29 | 4u << 20;
        x[2] = 32; x[5] = Title::map(input); x[6] = Title::map(input + kPackets * 2048); x[7] = Title::map(ring);
        set_ratio(ratio);
        for (uint32_t k = 0; k < channels; ++k) { uint32_t* w = t.dma(2 * i + k).word; w[0] = w[1] = 0; w[2] = Title::map(pcm + k * 512); w[3] = 0x103; }
        t.wait(t.order(7, i));
    }
    ~Voice() { for (void* p : {static_cast<void*>(input), static_cast<void*>(ring), static_cast<void*>(pcm)}) call<void>("ApuFree", p); }
    void set_ratio(float r) { uint32_t* w = t.src(i).word; w[1] = 0x400000 | uint32_t(r * 262144.0f); w[4] = uint32_t(r * 262144.0f); }
    void fill(uint32_t which) {
        uint8_t* to = input + which * kPackets * 2048;
        std::memset(to, 0, kPackets * 2048);
        for (uint32_t p = 0; p < kPackets && next < sound.packets.size() / 2048; ++p, ++next) std::memcpy(to + p * 2048, &sound.packets[next * 2048], 2048);
    }
    uint32_t commands(uint64_t* l, uint32_t first) {        // of this sound in the list
        const uint64_t left = first, right = channels == 2 ? first + 1 : first;
        uint32_t n = 0;
        for (uint32_t k = 0; k < channels; ++k) l[n++] = 0x802001 | uint64_t(first + k) << 33;
        l[n++] = 2 | uint64_t(i) << 13 | left << 25 | right << 38;
        for (uint32_t k = 0; k < channels; ++k) l[n++] = 16 | uint64_t(first + k) << 14 | uint64_t(2 * i + k) << 27;
        return n;
    }
    uint32_t held(uint32_t k) { const uint32_t w = acp::load(t.dma(2 * i + k).word[1]), r = w & 31, wr = w >> 8 & 31; return w >> 16 & 1 ? 4 : (wr + 4 - r) % 4; }
    void take() {
        for (uint32_t k = 0; k < channels; ++k) {
            CHECK_EQ(held(k), 4u);
            const uint32_t r = acp::load(t.dma(2 * i + k).word[1]) & 31;
            out[k].insert(out[k].end(), pcm + k * 512 + r * 128, pcm + k * 512 + r * 128 + 512);
            taken[k] = t.order(0x10, 2 * i + k, 4);
        }
        while (!(acp::load(t.xma(i).word[0]) >> (20 + turn) & 1) && t.done >= asked[turn] && next < sound.packets.size() / 2048) { fill(turn); asked[turn] = t.order(0x13, i, turn); turn ^= 1; t.wait(asked[turn ^ 1]); }
        t.wait(taken[channels - 1]);
    }
};

xma_test::Stream make_tone(uint32_t channels, uint32_t frames, double hz) {
    xma_test::Options o; o.channels = channels; o.frames = frames;
    return xma_test::encode(o, [hz](uint32_t c, int64_t at) { return 0.4 * std::sin(2 * xma_test::kPi * hz * (c + 1) * double(at) / 48000); });
}
// The writer of streams is slow (minutes in an emulated ARM64): NUE_XONE_RECORD keeps what it makes in that folder, NUE_XONE_RECORDED takes it from there.
xma_test::Stream tone(uint32_t channels, uint32_t frames, double hz) {
    const char *keep = std::getenv("NUE_XONE_RECORD"), *kept = std::getenv("NUE_XONE_RECORDED");
    const std::string name = "/tone_" + std::to_string(channels) + "_" + std::to_string(frames) + "_" + std::to_string(int(hz));
    xma_test::Stream s;
    if (kept) if (std::ifstream f{kept + name, std::ios::binary}) {
        uint32_t n[2] = {};
        f.read(reinterpret_cast<char*>(n), sizeof n);
        s.channels = channels; s.frames = frames;
        s.packets.resize(n[0]);
        s.frame_bit.resize(n[1]);
        f.read(reinterpret_cast<char*>(s.packets.data()), n[0]);
        f.read(reinterpret_cast<char*>(s.frame_bit.data()), std::streamsize(n[1] * sizeof s.frame_bit[0]));
        CHECK(f.good());
        return s;
    }
    s = make_tone(channels, frames, hz);
    if (keep) {
        std::ofstream f(keep + name, std::ios::binary);
        const uint32_t n[2] = {uint32_t(s.packets.size()), uint32_t(s.frame_bit.size())};
        f.write(reinterpret_cast<const char*>(n), sizeof n).write(reinterpret_cast<const char*>(s.packets.data()), n[0]).write(reinterpret_cast<const char*>(s.frame_bit.data()), std::streamsize(n[1] * sizeof s.frame_bit[0]));
    }
    return s;
}
// How far `v` is from a sine of that frequency (its best amplitude and phase), as a part of its size.
double wrong(const std::vector<float>& v, size_t from, size_t to, double hz) {
    double ss = 0, sc = 0, cc = 0, vs = 0, vc = 0, vv = 0;
    for (size_t n = from; n < to; ++n) { const double a = 2 * xma_test::kPi * hz * double(n) / 48000, s = std::sin(a), c = std::cos(a); ss += s * s; sc += s * c; cc += c * c; vs += v[n] * s; vc += v[n] * c; vv += double(v[n]) * v[n]; }
    const double d = ss * cc - sc * sc, a = (vs * cc - vc * sc) / d, b = (vc * ss - vs * sc) / d;
    return std::sqrt(std::max(0.0, vv - a * vs - b * vc) / vv);
}
}  // namespace

TEST_CASE(memory) {
    CHECK(call<uint32_t>("ApuMapVirtualAddress", &errno) == 0);
    void* all[64];
    for (int round = 0; round < 3; ++round) {
        for (uint32_t i = 0; i < 64; ++i) {
            uint32_t address = 0;
            CHECK_EQ(call<HResult>("ApuAlloc", &all[i], &address, 100 + i * 700, 1u << (i % 13), 1u), S_Ok);
            CHECK(address == Title::map(all[i]) && address % (1u << (i % 13)) == 0 && call<void*>("ApuMapApuAddress", address) == all[i]);
            CHECK(call<uint8_t>("ApuIsVirtualAddressValid", all[i], 1u << (i % 13)));
            std::memset(all[i], 0xCC, 100 + i * 700);
        }
        for (uint32_t i = 0; i < 64; ++i) call<void>("ApuFree", all[(i * 37) % 64]);
    }
    void* whole = nullptr;
    CHECK_EQ(call<HResult>("ApuAlloc", &whole, nullptr, 0x540000u, 0u, 1u), S_Ok);                          // nothing is lost in pieces
    CHECK_EQ(call<HResult>("ApuAlloc", &all[0], nullptr, 64u, 0u, 1u), E_OutOfMemory);
    CHECK_EQ(static_cast<uint8_t*>(whole)[777], 0);
    call<void>("ApuFree", whole);
    CHECK_EQ(call<HResult>("ApuAlloc", &all[0], nullptr, 64u, 3u, 1u), E_InvalidArg);
    CHECK_EQ(call<HResult>("ApuCreateHeap", 0x10000u, 0u), int32_t(0x800700B7));
}

TEST_CASE(sound) {                                          // whole, one speed: what the decoder gives, no sample lost at the changes of buffer
    Title t;
    for (const uint32_t channels : {1u, 2u}) {
        const auto s = tone(channels, 60, 440);
        Voice v(t, 5, s, 1.0f);
        const uint32_t n = v.commands(t.list, 100);
        for (uint32_t block = 0; block < 58; ++block) { t.run(n, 4); v.take(); }
        std::vector<uint8_t> payload;
        for (size_t p = 0; p < s.packets.size(); p += 2048) payload.insert(payload.end(), s.packets.begin() + p + 4, s.packets.begin() + p + 2048);
        nue_xma_decoder d = nullptr;
        nue_xma_decoder_create(48000, channels, &d);
        std::vector<int16_t> all(size_t(60) * 512 * channels);
        for (uint32_t f = 0; f < 60; ++f) CHECK_EQ(nue_xma_decode_frame_s16(d, payload.data(), payload.size(), uint64_t(s.frame_bit[f] / 16384) * 2044 * 8 + s.frame_bit[f] % 16384 - 32, &all[size_t(f) * 512 * channels], nullptr), NUE_OK);
        nue_xma_decoder_destroy(d);
        uint32_t different = 0;
        for (uint32_t k = 0; k < channels; ++k) for (size_t x = 0; x < v.out[k].size(); ++x) different += v.out[k][x] != float(all[(x + 192) * channels + k]) / 32768.0f;
        CHECK_EQ(different, 0u);
        CHECK_EQ(t.src_blocked + t.dma_blocked + t.errors, 0u);
    }
}

TEST_CASE(speeds) {
    Title t;
    const auto s = tone(2, 200, 700);
    for (const float ratio : {0.5f, 0.91875f, 1.3f, 2.0f, 3.7f}) {
        Voice v(t, 0, s, ratio);
        const uint32_t n = v.commands(t.list, 0);
        for (uint32_t block = 0; block < uint32_t(180 / ratio) && block < 100; ++block) { t.run(n, 4); v.take(); }
        for (uint32_t k = 0; k < 2; ++k) CHECK(wrong(v.out[k], 2048, v.out[k].size(), 700.0 * (k + 1) * double(uint32_t(ratio * 262144.0f)) / 262144.0) < 0.002);
        CHECK_EQ(t.src_blocked + t.dma_blocked, 0u);
    }
}

TEST_CASE(many) {
    Title t;
    std::vector<xma_test::Stream> sounds;
    for (uint32_t i = 0; i < 8; ++i) sounds.push_back(tone(1 + i % 2, 40, 200 + 250 * i));
    std::vector<std::unique_ptr<Voice>> voices;
    uint32_t n = 0, buffer = 0;
    for (uint32_t i = 0; i < 40; ++i) { voices.push_back(std::make_unique<Voice>(t, i, sounds[i % 8], 1.0f)); n += voices[i]->commands(t.list + n, buffer); buffer += voices[i]->channels; }
    const auto start = std::chrono::steady_clock::now();
    for (uint32_t block = 0; block < 36; ++block) { t.run(n, 4); for (auto& v : voices) v->take(); }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("  40 sounds, %.0f ms of each in %.1f ms\n", 36 * 512 / 48.0, ms);
    for (uint32_t i = 0; i < 40; ++i) for (uint32_t k = 0; k < voices[i]->channels; ++k) CHECK(wrong(voices[i]->out[k], 1024, voices[i]->out[k].size(), (200.0 + 250 * (i % 8)) * (k + 1)) < 0.01);
    CHECK_EQ(t.src_blocked + t.dma_blocked + t.errors, 0u);
}

TEST_CASE(cleared) {                                        // a title starts an empty context to clear it, and fills it before the processor gets there
    Title t;
    const auto s = tone(1, 12, 500);
    std::vector<float> first;
    {
        Voice v(t, 3, s, 1.0f);
        const uint32_t n = v.commands(t.list, 7);
        for (uint32_t block = 0; block < 3; ++block) { t.run(n, 4); v.take(); }
        std::memset(&t.xma(3), 0, sizeof(acp::XmaContext));
        t.wait(t.order(7, 3));
        for (const uint32_t w : t.xma(3).word) CHECK_EQ(w, 0u);
        const uint32_t blocked = t.src_blocked;
        t.run(n, 4);
        v.take();
        CHECK_EQ(t.src_blocked, blocked + 4);               // the last sound is gone, with what was left of it
        for (size_t x = v.out[0].size() - 512; x < v.out[0].size(); ++x) CHECK(v.out[0][x] == 0.0f);
        first.assign(v.out[0].begin(), v.out[0].begin() + 1536);
    }
    Voice v(t, 3, s, 1.0f);                                 // the same context again: the sound from its start
    const uint32_t n = v.commands(t.list, 7), blocked = t.src_blocked;
    for (uint32_t block = 0; block < 3; ++block) { t.run(n, 4); v.take(); }
    CHECK(v.out[0] == first);
    CHECK_EQ(t.src_blocked, blocked);
}

TEST_CASE(limits) {
    Title t;
    const auto s = tone(1, 6, 500);
    Voice v(t, 1, s, 1.0f);
    const uint32_t n = v.commands(t.list, 7);
    t.run(n, 5);                                            // one more than the ring has room for
    CHECK_EQ(t.dma_blocked, 1u);
    v.take();
    for (uint32_t block = 0; block < 10; ++block) { t.run(n, 4); v.take(); }                               // past the end: silence, and the title is told
    CHECK(t.src_blocked > 0);
    CHECK(v.out[0].back() == 0.0f);
    t.list[0] = 31;
    t.run(1, 1);
    const uint32_t data[4] = {4, 12};
    CHECK_EQ(t.submit(1, 0, data), S_Ok);                   // a list outside the memory
    t.wait(t.order(0x77, 0));
    t.poll();
    CHECK_EQ(t.errors, 1u);
    CHECK_EQ(t.submit(7, 1, nullptr), E_Pointer);
    acp::Allocation again{};
    again.count[0] = 1;
    CHECK_EQ(call<HResult>("AcpHalAllocateShapeContexts", &again), int32_t(0x800700B7));
}

TEST_MAIN_BEGIN
    configure({});
    add_builtin_libraries();
    add_audio({.silent = true});
    CHECK_EQ(call<HResult>("ApuCreateHeap", 0x500000u, 0x40000u), S_Ok);
    RUN(memory);
    RUN(sound);
    RUN(speeds);
    RUN(many);
    RUN(cleared);
    RUN(limits);
TEST_MAIN_END
