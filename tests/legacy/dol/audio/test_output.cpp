// The way out: which rates the voices get, that a clock which is no clock stays silent, and what is heard when it is one.
#include "legacy/host_sound/by_hand.hpp"
#include "nue_test.h"
#include "output/nue_sink.hpp"
#include "output/pace.hpp"
#include "test_common.hpp"

#include <algorithm>

using namespace audio_test;

namespace {
// The console's clock and the host's, with a speed between them, and a sound of steady levels on both ways.
struct Playing {
    ByHand device;
    TestMachine console;
    uint64_t host = 5000000000;
    double speed;
    std::unique_ptr<SoundSink> sink;
    std::vector<float> heard;
    explicit Playing(double speed_, bool wii = false) : console(wii), speed(speed_), sink(audio::make_nue_sink(console.clock, [this] { return host; })) {}

    // Milliseconds of the console, in blocks of 64 frames of its DMA or 56 of its disc.
    void play(int ms, int left, int right, bool disc = false, float l = 1, float r = 1) {
        std::vector<int16_t> block(disc ? 112 : 128);
        for (size_t i = 0; i < block.size(); i += 2) { block[i] = int16_t(left); block[i + 1] = int16_t(right); }
        const uint64_t end = console.clock.now() + console.clock.microseconds(uint64_t(ms) * 1000), step = console.clock.rate() * (block.size() / 2) / 48000;
        while (console.clock.now() < end) {
            console.clock.advance(step);
            host += uint64_t(double(block.size() / 2) / 48000 * 1e9 / speed);
            if (disc) sink->stream(block, 48000, l, r);
            else sink->push(block, 48000);
            device.render(uint32_t(block.size() / 2), heard);
        }
    }
    bool silent() const { return std::all_of(heard.begin(), heard.end(), [](float x) { return x == 0; }); }
};
}  // namespace

TEST_CASE(rates_in_hertz) {
    CHECK_EQ(audio::true_rate(40500000, 48000), 48043u);
    CHECK_EQ(audio::true_rate(40500000, 32000), 32028u);            // 32028.47
    CHECK_EQ(audio::true_rate(60750000, 48000), 48000u);
    CHECK_EQ(audio::true_rate(60750000, 32000), 32000u);
}

TEST_CASE(a_pace) {
    audio::Pace p;
    constexpr uint64_t ms = 1000000, tick = 40500;                  // of a millisecond
    CHECK(!p.real(0, 40500000, 7 * ms));                            // nobody knows yet
    CHECK(!p.real(30 * tick, 40500000, 37 * ms));
    CHECK(p.real(50 * tick, 40500000, 57 * ms));
    CHECK(p.real(3000 * tick, 40500000, 58 * ms));                  // until the next look
    CHECK(!p.real(3000 * tick, 40500000, 107 * ms));                // three seconds in fifty milliseconds
    CHECK(!p.real(3001 * tick, 40500000, 157 * ms));                // one millisecond in fifty
    CHECK(p.real(3046 * tick, 40500000, 207 * ms));                 // slow, and real
    CHECK(p.real(13046 * tick, 40500000, 10207 * ms));              // long silence between two sounds
}

TEST_CASE(both_sounds_are_heard) {
    Playing p(1);
    p.play(40, 16384, -8192);
    CHECK(p.silent());
    p.play(200, 16384, -8192);
    const size_t n = p.heard.size();
    CHECK_NEAR(p.heard[n - 2], 0.5, 1e-3);
    CHECK_NEAR(p.heard[n - 1], -0.25, 1e-3);
    p.play(400, 0, 0);
    p.heard.clear();
    p.play(300, 16384, 16384, true, 0.5f, 0.25f);                   // the disc, with its levels
    CHECK_NEAR(p.heard[p.heard.size() - 2], 0.25, 1e-3);
    CHECK_NEAR(p.heard[p.heard.size() - 1], 0.125, 1e-3);
    p.play(100, 16384, 16384, true, 0, 1);
    CHECK_NEAR(p.heard[p.heard.size() - 2], 0.0, 1e-3);
    CHECK_NEAR(p.heard[p.heard.size() - 1], 0.5, 1e-3);
}

TEST_CASE(a_test_makes_no_sound) {
    Playing fast(200);                                              // a guest that runs through minutes in a moment
    fast.play(20000, 16384, 16384);
    CHECK(fast.silent());
    Playing slow(0.1);
    slow.play(2000, 16384, 16384, true);
    CHECK(slow.silent());
    slow.speed = 1;                                                 // and one that finds its pace
    slow.play(300, 16384, 16384, true);
    CHECK_NEAR(slow.heard.back(), 0.5, 1e-3);
}

TEST_CASE(the_sink_of_the_ports) {                                  // with the host's own clock: the console's stands still
    ByHand device;
    TestMachine console;
    const auto sink = make_nue_sink(console.clock);
    const std::vector<int16_t> block(64, 16384);
    for (int i = 0; i < 100; ++i) sink->push(block, 48000);
    const std::vector<float> heard = device.render(4800);
    CHECK(std::all_of(heard.begin(), heard.end(), [](float x) { return x == 0; }));
}

TEST_MAIN_BEGIN
RUN(rates_in_hertz);
RUN(a_pace);
RUN(both_sounds_are_heard);
RUN(a_test_makes_no_sound);
RUN(the_sink_of_the_ports);
TEST_MAIN_END
