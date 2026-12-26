// The samples themselves: what a title writes is what the output gets, whatever the format, across the end of the buffer, with volumes and pauses.
#include "guest.hpp"
#include "nue_legacy/xone/library.hpp"
#include "nue_legacy/xone/system.hpp"
#include "nue_test.h"
#include "kernel/api.hpp"
#include "wasapi/stream.hpp"

#include <algorithm>
#include <thread>
using namespace nue::legacy::xone;
using namespace nue::legacy::xone::audio;

namespace {
struct Hand final : Output {                                // the test is the device
    Hand(Pull p, void* u) : pull(p), user(u) { last = this; }
    ~Hand() override { last = nullptr; }
    bool start() override { running = true; return true; }
    void stop() override { running = false; }
    int64_t latency() const override { return 123; }
    std::vector<float> take(uint32_t frames, uint32_t channels) { std::vector<float> v(size_t(frames) * channels, 9.0f); if (running) pull(user, v.data(), frames); return v; }
    const Pull pull; void* const user; bool running = false;
    static inline Hand* last = nullptr;
};
constexpr Samples kStereo{Samples::Kind::F32, 2, 48000, 8};
void write(Stream& s, uint32_t frames, float first, uint32_t flags = 0) {
    void* p = nullptr;
    CHECK_EQ(s.get_buffer(frames, &p), S_Ok);
    if (!p) return;
    for (uint32_t i = 0; i < frames * 2; ++i) static_cast<float*>(p)[i] = first + float(i);
    CHECK_EQ(s.release_buffer(frames, flags), S_Ok);
}
}  // namespace

TEST_CASE(formats) {
    const WaveFormat pcm16{1, 2, 48000, 192000, 4, 16, 0}, pcm24{1, 2, 48000, 288000, 6, 24, 0}, pcm8{1, 1, 48000, 48000, 1, 8, 0}, odd{1, 2, 48000, 192000, 4, 12, 0}, adpcm{2, 2, 48000, 192000, 4, 16, 0};
    Samples s;
    CHECK(parse(pcm16, s) && s.kind == Samples::Kind::S16 && s.frame_bytes == 4);
    float f[4];
    const int16_t a[] = {-32768, 16384, 0, 32767};
    to_float(s, a, f, 2);
    CHECK(f[0] == -1.0f && f[1] == 0.5f && f[2] == 0.0f && f[3] == 32767.0f / 32768.0f);
    CHECK(parse(pcm24, s));
    const uint8_t b[] = {0, 0, 0x80, 0, 0, 0x40};
    to_float(s, b, f, 1);
    CHECK(f[0] == -1.0f && f[1] == 0.5f);
    CHECK(parse(pcm8, s));
    const uint8_t c[] = {0, 192};
    to_float(s, c, f, 2);
    CHECK(f[0] == -1.0f && f[1] == 0.5f);
    CHECK(!parse(odd, s));
    CHECK(!parse(adpcm, s));
    for (const uint32_t n : {2u, 6u, 8u}) { const WaveFormatExtensible x = mix_format(n); CHECK(parse(x.basic, s) && s.kind == Samples::Kind::F32 && s.channels == n && s.rate == 48000); }
}

TEST_CASE(samples) {
    Stream s(kStereo, 1000, false);
    Hand& device = *Hand::last;
    CHECK_EQ(s.start(), S_Ok);
    float next = 0;
    uint32_t wrong = 0;
    for (int round = 0; round < 50; ++round) {              // 700 frames in, 700 out, in blocks that never match the buffer's end
        write(s, 700, float(round * 1400));
        for (const uint32_t n : {256u, 256u, 188u}) for (const float v : device.take(n, 2)) wrong += v != next++;
    }
    CHECK_EQ(wrong, 0u);
    CHECK_EQ(s.padding(), 0u);
    write(s, 10, 1);
    auto v = device.take(16, 2);
    CHECK(v[0] == 1 && v[19] == 20 && v[20] == 0 && v[31] == 0);                                           // it ran dry: silence, and nothing lost
    write(s, 4, 1, 2);
    v = device.take(4, 2);
    CHECK(v[0] == 0 && v[7] == 0);                                                                         // told to be silent
    write(s, 4, 4);
    s.volume = 0.5f;
    s.channel_volume[1] = 0.5f;
    v = device.take(2, 2);
    CHECK(v[0] == 2 && v[1] == 1.25f && v[2] == 3 && v[3] == 1.75f);
    s.mute = true;
    v = device.take(1, 2);
    CHECK(v[0] == 0 && v[1] == 0);
    CHECK_EQ(s.padding(), 1u);
    CHECK_EQ(s.stop(), S_Ok);
    CHECK_EQ(s.padding(), 1u);
    CHECK_EQ(s.reset(), S_Ok);
    CHECK_EQ(s.padding(), 0u);
    uint64_t at, when;
    s.position(at, when);
    CHECK_EQ(at, 0u);
    CHECK_EQ(s.latency(), 123);
}

TEST_CASE(events) {                                         // one per block of the device
    Stream s(kStereo, 960, true);
    Hand& device = *Hand::last;
    const uint64_t e = kernel::CreateEventExW(nullptr, nullptr, 0, 0x1F0003);
    CHECK_EQ(s.start(), kEventNotSet);
    CHECK_EQ(s.set_event(0x7FFFFF0), int32_t(0x80070006));
    CHECK_EQ(s.set_event(e), S_Ok);
    CHECK_EQ(s.start(), S_Ok);
    CHECK_EQ(kernel::WaitForSingleObject(e, 20), 258u);
    for (int i = 0; i < 100; ++i) { device.take(480, 2); CHECK_EQ(kernel::WaitForSingleObject(e, 2000), 0u); }
    kernel::CloseHandle(e);                                 // the stream keeps the event itself
    device.take(480, 2);
}

TEST_CASE(together) {                                       // a title that writes while the device takes
    Stream s(kStereo, 960, false);
    Hand& device = *Hand::last;
    s.start();
    constexpr uint32_t kFrames = 400000;
    std::thread title([&] {
        for (uint32_t done = 0; done < kFrames;) {
            const uint32_t n = std::min(960 - s.padding(), kFrames - done);
            if (!n) { std::this_thread::yield(); continue; }
            void* p;
            s.get_buffer(n, &p);
            for (uint32_t i = 0; i < n; ++i) static_cast<float*>(p)[2 * i] = static_cast<float*>(p)[2 * i + 1] = float(done + i + 1);
            s.release_buffer(n, 0);
            done += n;
        }
    });
    uint32_t next = 1, wrong = 0;
    while (next <= kFrames) { const auto v = device.take(128, 2); for (uint32_t i = 0; i < 128 && v[2 * i]; ++i, ++next) wrong += v[2 * i] != float(next) || v[2 * i + 1] != float(next); }
    title.join();
    CHECK_EQ(wrong, 0u);
}

TEST_MAIN_BEGIN
    configure({});
    add_builtin_libraries();
    set_output([](OutputFormat, Output::Pull pull, void* user) -> std::unique_ptr<Output> { return std::make_unique<Hand>(pull, user); });
    RUN(formats);
    RUN(samples);
    RUN(events);
    RUN(together);
TEST_MAIN_END
