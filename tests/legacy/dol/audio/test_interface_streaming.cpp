// The audio interface: a counter that agrees with the time base, its interrupt, and the disc's sound with its rate and its levels.
#include "nue_test.h"
#include "test_common.hpp"

#include <algorithm>

using namespace audio_test;

namespace {
constexpr uint32_t kPlay = 1, k48 = 2, kMask = 4, kDone = 8, kHold = 16, kClear = 32, kDma32 = 64;

struct Streaming : Sound {
    explicit Streaming(bool wii = false) : Sound(wii), ai(AudioInterface::create(console.machine, *dsp, sink)) {}
    std::unique_ptr<AudioInterface> ai;
    uint32_t control() { return ai->read(0, 4); }
    void control(uint32_t v) { ai->write(0, v, 4); }
    uint32_t count() { return ai->read(8, 4); }
    void pass(uint64_t ticks) { console.clock.advance(ticks); }
    bool line() const { return console.interrupts.is(Interrupt::Streaming); }
    uint32_t raised() const { return console.interrupts.raised[uint32_t(Interrupt::Streaming)]; }
};
}  // namespace

TEST_CASE(the_counter_and_the_time_base) {
    const struct { bool wii; uint32_t rate, after_a_second; } expected[] = {{false, k48, 48042}, {false, 0, 32028}, {true, k48, 48000}, {true, 0, 32000}};
    for (const auto& e : expected) {
        Streaming s(e.wii);
        CHECK_EQ(s.count(), 0u);
        s.pass(12345);
        CHECK_EQ(s.count(), 0u);                                    // its clock stands
        s.control(kPlay | e.rate);
        const uint64_t second = s.console.clock.rate();
        const double each = double(second) / (54e6 / (e.wii ? 1125 : 1124) * (e.rate ? 1 : 2.0 / 3));
        int wrong = 0;
        for (uint64_t at = 0; at < second;) {
            const uint64_t step = std::min<uint64_t>(977, second - at);
            s.pass(step);
            at += step;
            const double exact = double(at) / each;                 // as soon as a frame is over, and not before
            wrong += double(s.count()) > exact + 1e-6 || double(s.count()) < exact - 1 - 1e-6;
        }
        CHECK_EQ(wrong, 0);
        CHECK_EQ(s.count(), e.after_a_second);
        for (int i = 1; i < 100; ++i) s.pass(second);               // and it does not drift
        CHECK_EQ(s.count(), uint32_t(100 * double(second) / each + 1e-6));
    }
}

TEST_CASE(stopping_and_clearing) {
    Streaming s;
    s.control(kPlay | k48);
    s.pass(843 * 100);
    s.control(k48);
    CHECK_EQ(s.count(), 100u);
    s.pass(843 * 50);
    CHECK_EQ(s.count(), 100u);
    s.control(kPlay | k48);
    s.pass(843 * 10);
    CHECK_EQ(s.count(), 110u);
    s.control(kPlay | k48 | kClear);
    CHECK_EQ(s.count(), 0u);
    CHECK_EQ(s.control(), kPlay | k48);                             // the bit does not stay
    s.pass(843);
    CHECK_EQ(s.count(), 1u);
    s.ai->write(8, 1234, 4);                                        // for reading only
    CHECK_EQ(s.count(), 1u);
    CHECK_EQ(s.ai->read(10, 2), 1u);
    CHECK_EQ(s.ai->read(11, 1), 1u);
    CHECK_EQ(s.ai->read(8, 1), 0u);
}

// AIInit measures from the edge of a frame at 32 kHz to the next edge after it has asked for 48 kHz. It takes less than 28.5 microseconds, or 34.5 to 39, as an answer and
// tries again for everything else, for ever.
TEST_CASE(the_sdk_measures_the_clocks) {
    for (const bool wii : {false, true}) {
        Streaming s(wii);
        const uint64_t us = s.console.clock.rate() / 1000000;
        for (int start = 0; start < 40; ++start) {
            const auto next_edge = [&s] {
                const uint32_t before = s.count();
                while (s.count() == before) s.pass(13);
                return s.console.clock.now();
            };
            s.pass(uint64_t(start) * 37);
            s.control(kPlay | kClear);
            const uint64_t at32 = next_edge();
            s.control(kPlay | k48);
            const uint64_t at48 = next_edge();
            CHECK(at48 - at32 < 28 * us && at48 - at32 > 19 * us);
            s.control(0);
        }
    }
}

TEST_CASE(the_interrupt) {
    Streaming s;
    s.ai->write(12, 100, 4);
    CHECK_EQ(s.ai->read(12, 4), 100u);
    s.control(kPlay | k48 | kMask);
    s.pass(843 * 100 - 1);
    CHECK_EQ(s.raised(), 0u);
    s.pass(1);
    CHECK(s.line());
    CHECK(s.control() & kDone);
    CHECK_EQ(s.count(), 100u);
    s.ai->write(12, 150, 4);
    s.control(s.control());                                         // writing the 1 acknowledges
    CHECK(!s.line());
    CHECK(!(s.control() & kDone));
    s.pass(843 * 50);
    CHECK_EQ(s.raised(), 2u);
    s.control(kPlay | k48 | kDone);

    s.ai->write(12, 200, 4);                                        // without the mask it is remembered
    s.pass(843 * 60);
    CHECK(!s.line());
    CHECK(s.control() & kDone);
    s.control(kPlay | k48 | kMask);
    CHECK(s.line());
    s.control(kPlay | k48 | kMask | kDone | kHold);                 // held back: it does not come
    s.ai->write(12, 300, 4);
    s.pass(843 * 200);
    CHECK(!s.line());
    CHECK(!(s.control() & kDone));

    s.control(kMask | k48);                                         // and not while the clock stands
    s.ai->write(12, s.count() + 1, 4);
    s.pass(1000000);
    CHECK(!s.line());
    s.control(kPlay | kMask | k48 | kClear);
    s.ai->write(12, 10, 4);
    s.control(kPlay | kMask);                                       // at another rate the counter gets there at another time
    s.pass(12644);
    CHECK(!s.line());
    s.pass(1);
    CHECK(s.line());
}

TEST_CASE(the_sound_of_the_disc) {
    Streaming s;
    int blocks = 0;
    bool plays = false;
    s.ai->set_stream([&](std::span<uint8_t> block) {
        CHECK_EQ(block.size() % 4, 0u);
        if (!plays) return false;
        for (size_t i = 0; i + 4 <= block.size(); i += 4) {
            const int16_t frame[2] = {int16_t(1000 + blocks), int16_t(-blocks)};
            std::memcpy(&block[i], frame, 4);
        }
        ++blocks;
        return true;
    });
    s.ai->write(4, 0x40FF, 4);                                      // left as it is, right at a quarter
    CHECK_EQ(s.ai->read(4, 4), 0x40FFu);
    s.pass(1000000);
    CHECK_EQ(s.sink.disc.size(), 0u);
    s.control(kPlay | k48);
    s.pass(843 * 280);
    CHECK_EQ(s.sink.disc.size(), 0u);                               // the drive plays nothing yet; the counter counts
    CHECK_EQ(s.count(), 280u);
    plays = true;
    s.pass(843 * 2800);
    CHECK_EQ(s.sink.disc.size(), 5600u);
    CHECK_EQ(blocks, 100);
    CHECK_EQ(s.sink.disc[0], 1000);
    CHECK_EQ(s.sink.disc[1], 0);
    CHECK_EQ(s.sink.disc[5598], 1099);
    CHECK_EQ(s.sink.disc[5599], -99);
    CHECK_EQ(s.sink.disc_rates.back(), 48000u);
    CHECK_NEAR(s.sink.left, 1.0, 1e-6);
    CHECK_NEAR(s.sink.right, 64.0 / 255, 1e-6);
    CHECK_EQ(s.sink.mixed.size(), 0u);
    s.control(kPlay);
    s.pass(2529 * 14);
    CHECK_EQ(s.sink.disc.size(), 5656u);
    CHECK_EQ(s.sink.disc_rates.back(), 32000u);
    s.control(0);
    s.pass(1000000);
    CHECK_EQ(s.sink.disc.size(), 5656u);
    CHECK_EQ(s.console.clock.waiting(), size_t(0));
}

TEST_CASE(the_rate_of_the_dma) {
    Streaming s;
    s.cpu.play(0x10000, 32);
    s.pass(843 * 8);
    CHECK_EQ(s.sink.mixed_rates.back(), 48000u);
    s.control(kDma32);
    s.pass(843 * 12);
    CHECK_EQ(s.sink.mixed_rates.size(), 2u);
    CHECK_EQ(s.sink.mixed_rates.back(), 32000u);
    s.control(0);
    s.pass(843 * 8);
    CHECK_EQ(s.sink.mixed_rates.size(), 3u);
    CHECK_EQ(s.sink.mixed_rates.back(), 48000u);
}

TEST_MAIN_BEGIN
RUN(the_counter_and_the_time_base);
RUN(stopping_and_clearing);
RUN(the_sdk_measures_the_clocks);
RUN(the_interrupt);
RUN(the_sound_of_the_disc);
RUN(the_rate_of_the_dma);
TEST_MAIN_END
