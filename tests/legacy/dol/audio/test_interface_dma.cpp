// The DMA of finished sound: what arrives, when, and how often it interrupts.
#include "nue_test.h"
#include "test_common.hpp"

using namespace audio_test;

namespace {
constexpr uint64_t kBlock = 843 * 8;                                // ticks of the time base for eight frames at the GameCube's 48 kHz

// Big-endian, right before left: frame n is -n on the left and n on the right.
void ramp(Memory& memory, uint32_t address, uint32_t frames, int first) {
    for (uint32_t f = 0; f < frames; ++f) {
        uint8_t* p = memory.at(address + 4 * f, 4);
        ppc::to_be<int16_t>(p, int16_t(first + int(f)));
        ppc::to_be<int16_t>(p + 2, int16_t(-(first + int(f))));
    }
}
int wrong(const std::vector<int16_t>& heard, size_t from, int first, size_t frames) {
    int n = 0;
    for (size_t f = 0; f < frames; ++f) n += heard[2 * (from + f)] != int16_t(-(first + int(f))) || heard[2 * (from + f) + 1] != int16_t(first + int(f));
    return n;
}
}  // namespace

TEST_CASE(a_ramp_arrives_whole) {
    Sound s;
    s.cpu.control(0x0954);
    ramp(s.console.memory, 0x10000, 160, 1);                        // two buffers of 80 frames, 10 blocks
    s.cpu.play(0x80010000, 320);
    CHECK_EQ(s.cpu.read(0x36), 0x800Au);
    CHECK_EQ(s.raised(), 0u);
    s.console.clock.advance(100);
    CHECK_EQ(s.raised(), 1u);                                       // the first buffer has begun: say what comes after it
    s.cpu.acknowledge(Processor::kDma);
    s.cpu.write(0x30, 0x0001); s.cpu.write(0x32, 0x0140);
    CHECK_EQ(s.cpu.read(0x3A), 9u);                                 // blocks behind the one that plays
    s.console.clock.advance(kBlock - 101);
    CHECK_EQ(s.sink.mixed.size(), 0u);
    s.console.clock.advance(1);
    CHECK_EQ(s.sink.mixed.size(), 16u);
    CHECK_EQ(s.cpu.read(0x3A), 8u);
    s.console.clock.advance(8 * kBlock);
    CHECK_EQ(s.cpu.read(0x3A), 0u);
    CHECK_EQ(s.raised(), 1u);
    s.console.clock.advance(kBlock);
    CHECK_EQ(s.raised(), 2u);                                       // the second one plays
    CHECK_EQ(s.cpu.read(0x3A), 9u);
    s.cpu.acknowledge(Processor::kDma);
    s.console.clock.advance(10 * kBlock);
    CHECK_EQ(s.raised(), 3u);
    CHECK_EQ(s.sink.mixed.size(), 320u);
    CHECK_EQ(wrong(s.sink.mixed, 0, 1, 160), 0);
    CHECK_EQ(s.sink.mixed[0], -1);                                  // left first
    CHECK_EQ(s.sink.mixed[1], 1);
    for (const uint32_t rate : s.sink.mixed_rates) CHECK_EQ(rate, 48000u);

    s.cpu.write(0x36, 0);                                           // off
    s.cpu.acknowledge(Processor::kDma);
    s.console.clock.advance(100 * kBlock);
    CHECK_EQ(s.sink.mixed.size(), 320u);
    CHECK_EQ(s.raised(), 3u);
    CHECK_EQ(s.cpu.read(0x3A), 0u);
    CHECK_EQ(s.console.clock.waiting(), size_t(0));
}

// A game's sound for ten seconds: the handler answers every interrupt with the next buffer. 5 ms of sound as the SDK does it: 640 bytes, 160 frames.
TEST_CASE(the_interrupts_keep_time) {
    for (const bool wii : {false, true})
        for (const uint32_t rate : {48000u, 32000u}) {
            Sound s(wii);
            s.dsp->set_rate(rate);
            s.cpu.control(0x0954);
            const uint64_t second = s.console.clock.rate();
            int made = 1, handled = 0;
            const auto buffer = [&] {
                const uint32_t address = 0x20000 + (uint32_t(handled) & 1) * 0x1000;
                ramp(s.console.memory, address, 160, made);
                made += 160;
                return address;
            };
            s.cpu.play(buffer(), 640);
            for (uint64_t ms = 0; ms < 10000; ++ms) {
                s.console.clock.advance(second / 1000);
                if (!s.line()) continue;
                s.cpu.acknowledge(Processor::kDma);
                ++handled;
                const uint32_t address = buffer();
                s.cpu.write(0x30, address >> 16);
                s.cpu.write(0x32, address & 0xFFFF);
            }
            const double hertz = 54e6 / (wii ? 1125 : 1124) * rate / 48000, frames = 10 * hertz;
            CHECK_EQ(s.sink.mixed.size() / 2, size_t(uint64_t(frames) / 8 * 8));
            CHECK_EQ(handled, 1 + int(uint64_t(frames) / 160));
            CHECK_EQ(int(s.raised()), handled);
            CHECK_EQ(wrong(s.sink.mixed, 0, 1, s.sink.mixed.size() / 2), 0);        // not one frame twice, or lost
        }
}

TEST_CASE(another_rate_in_between) {
    Sound s;
    s.cpu.control(0x0954);
    ramp(s.console.memory, 0x10000, 80, 1);
    s.cpu.play(0x10000, 320);
    s.console.clock.advance(5 * kBlock);
    CHECK_EQ(s.sink.mixed.size(), 5u * 16);
    s.dsp->set_rate(32000);
    s.console.clock.advance(kBlock);
    CHECK_EQ(s.sink.mixed.size(), 5u * 16);
    s.console.clock.advance(kBlock / 2);
    CHECK_EQ(s.sink.mixed.size(), 6u * 16);
    CHECK_EQ(s.sink.mixed_rates[4], 48000u);
    CHECK_EQ(s.sink.mixed_rates[5], 32000u);
    CHECK_EQ(wrong(s.sink.mixed, 0, 1, 48), 0);
}

TEST_CASE(edges) {
    Sound s;
    s.cpu.control(0x0954);
    s.cpu.play(0x10000, 0);                                         // nothing to play: the interrupt comes, and no sound
    s.console.clock.advance(kBlock - 1);
    CHECK_EQ(s.raised(), 1u);
    s.cpu.acknowledge(Processor::kDma);
    s.console.clock.advance(1);
    CHECK_EQ(s.raised(), 2u);
    CHECK_EQ(s.sink.mixed.size(), 0u);
    s.cpu.control(0x0955);                                          // a reset of the DSP ends it
    CHECK_EQ(s.cpu.read(0x36), 0u);
    CHECK_EQ(s.console.clock.waiting(), size_t(0));

    s.cpu.control(0x0954 | Processor::kFlags);
    s.cpu.play(0x03000000, 64);                                     // no memory there: silence of the right length
    s.console.clock.advance(2 * kBlock);
    CHECK_EQ(s.sink.mixed.size(), 32u);
    CHECK_EQ(wrong(s.sink.mixed, 0, 0, 1), 0);
    s.cpu.write(0x3A, 77);                                          // not for writing
    CHECK_EQ(s.cpu.read(0x3A), 1u);

    // The upper half of the address has as many bits as the console has memory for.
    s.cpu.write(0x30, 0xFFFF); s.cpu.write(0x32, 0xFFFF);
    CHECK_EQ(s.cpu.read(0x30), 0x03FFu);
    CHECK_EQ(s.cpu.read(0x32), 0xFFE0u);
    Sound wii(true);
    wii.cpu.write(0x30, 0xFFFF);
    CHECK_EQ(wii.cpu.read(0x30), 0x1FFFu);
    ramp(wii.console.memory, 0x10010000, 8, 5);                     // sound from the second memory
    wii.cpu.play(0x90010000, 32);
    wii.console.clock.advance(1266 * 8);
    CHECK_EQ(wii.sink.mixed.size(), 16u);
    CHECK_EQ(wrong(wii.sink.mixed, 0, 5, 8), 0);
}

TEST_MAIN_BEGIN
RUN(a_ramp_arrives_whole);
RUN(the_interrupts_keep_time);
RUN(another_rate_in_between);
RUN(edges);
TEST_MAIN_END
