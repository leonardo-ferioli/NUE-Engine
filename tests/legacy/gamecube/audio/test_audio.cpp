// The parts of the GameCube's sound on a bus, at their addresses, and working with each other.
#include "encode_dtk.hpp"
#include "guest.hpp"
#include "legacy/dol/audio/test_common.hpp"
#include "nue_legacy/gamecube/audio/audio.hpp"
#include "nue_test.h"

#include <algorithm>
#include <cmath>

using namespace audio_test;

namespace {
constexpr uint32_t kDsp = 0x0C005000, kStreaming = 0x0C006C00;
}

TEST_CASE(everything_at_its_place) {
    FakeGuest guest;
    RecordingSink sink;
    const auto audio = gamecube::Audio::create(guest, {&sink, {}});
    CHECK(audio != nullptr);
    CHECK_EQ(guest.bus().read(kDsp + 0x0A, 2), 0x0804u);
    CHECK_EQ(guest.bus().read(kDsp + 0x16, 2), 1u);
    CHECK_EQ(guest.bus().read(kStreaming, 4), 0u);
    guest.bus().write(kStreaming + 0x0C, 0x1234, 4);
    CHECK_EQ(guest.bus().read(kStreaming + 0x0C, 4), 0x1234u);
    CHECK(audio->dsp().audio_ram() != nullptr);
    CHECK_EQ(audio->dsp().audio_ram()->bytes().size(), size_t(16) << 20);

    // Finished sound, at the rate that the other part was told.
    guest.bus().write(kStreaming, 0x40, 4);
    for (int i = 0; i < 16; ++i) ppc::to_be<int16_t>(guest.memory().at(0x8000 + 2 * uint32_t(i), 2), int16_t(i & 1 ? 100 + i : -100 - i));
    guest.bus().write(kDsp + 0x30, 0x0000, 2);
    guest.bus().write(kDsp + 0x32, 0x8000, 2);
    guest.bus().write(kDsp + 0x36, 0x8001, 2);
    guest.console.clock.advance(1265 * 8);
    CHECK_EQ(sink.mixed.size(), 16u);
    CHECK_EQ(sink.mixed[0], 101);
    CHECK_EQ(sink.mixed[1], -100);
    CHECK_EQ(sink.mixed_rates.back(), 32000u);
}

TEST_CASE(the_small_programs_are_there) {
    FakeGuest guest;
    RecordingSink sink;
    const auto audio = gamecube::Audio::create(guest, {&sink, {}});
    Processor cpu{audio->dsp()};
    put(guest.memory(), 0x3000, forged(kCardUnlock));
    put_words(guest.memory(), 0x2000, {0x80002100, 8, 0, 0x80002200});
    put_words(guest.memory(), 0x2200, {0xFFFFFFFF});
    CHECK_EQ(cpu.reset_and_run(), 0x8071FEEDu);
    cpu.boot(0x80003000, 32);
    CHECK_EQ(cpu.receive(), 0xDCD10000u);
    cpu.send(0xFF000000);
    cpu.send(0x80002000);
    CHECK_EQ(cpu.receive(), 0xDCD10003u);
    CHECK_EQ(word(guest.memory(), 0x2200), 0u);
    CHECK(guest.console.interrupts.is(Interrupt::Dsp));
}

TEST_CASE(a_track_of_the_disc) {
    constexpr size_t kBlocks = 50;
    std::vector<int16_t> pcm(kBlocks * 56);
    for (size_t i = 0; i < pcm.size() / 2; ++i) {
        pcm[2 * i] = int16_t(9000 * std::sin(double(i) * 0.05));
        pcm[2 * i + 1] = int16_t(-5000 * std::sin(double(i) * 0.02));
    }
    std::vector<uint8_t> track;
    dtk::Encoder encoder;
    for (size_t b = 0; b < kBlocks; ++b) {
        const std::vector<uint8_t> block = encoder.block(std::span(pcm).subspan(b * 56, 56));
        track.insert(track.end(), block.begin(), block.end());
    }

    FakeGuest guest;
    RecordingSink sink;
    size_t at = 0;
    const auto audio = gamecube::Audio::create(guest, {&sink, [&](std::span<uint8_t> block) {
        CHECK_EQ(block.size(), size_t(32));
        if (at + 32 > track.size()) return false;
        std::copy_n(track.begin() + ptrdiff_t(at), 32, block.begin());
        at += 32;
        return true;
    }});
    guest.bus().write(kStreaming + 4, 0x80FF, 4);
    guest.bus().write(kStreaming, 0x23, 4);                         // 48 kHz, from the beginning
    guest.console.clock.advance(843 * 28 * kBlocks);
    CHECK_EQ(sink.disc.size(), pcm.size());
    CHECK_EQ(sink.disc_rates.back(), 48000u);
    CHECK_NEAR(sink.left, 1.0, 1e-6);
    CHECK_NEAR(sink.right, 128.0 / 255, 1e-6);
    double worst = 0;
    for (size_t i = 0; i < std::min(pcm.size(), sink.disc.size()); ++i) worst = std::max(worst, std::fabs(double(pcm[i]) - sink.disc[i]));
    std::printf("  furthest sample: %.0f\n", worst);
    CHECK(worst < 100);

    guest.console.clock.advance(843 * 28 * 10);                     // the end of the track: silence, and the clock goes on
    CHECK_EQ(sink.disc.size(), pcm.size());
    CHECK_EQ(guest.bus().read(kStreaming + 8, 4), 28u * (kBlocks + 10));
    at = 0;                                                         // the same track again sounds the same: nothing of its end is left
    guest.console.clock.advance(843 * 28 * kBlocks);
    CHECK_EQ(sink.disc.size(), 2 * pcm.size());
    CHECK(sink.disc.size() == 2 * pcm.size() && std::equal(sink.disc.begin(), sink.disc.begin() + ptrdiff_t(pcm.size()), sink.disc.begin() + ptrdiff_t(pcm.size())));
}

TEST_CASE(without_a_sink_of_ones_own) {                             // NUE's mixer; a test's clock is no clock, so nothing is made that needs a device
    FakeGuest guest;
    const auto audio = gamecube::Audio::create(guest, {});
    CHECK(audio != nullptr);
    guest.bus().write(kStreaming, 0x03, 4);
    guest.bus().write(kDsp + 0x36, 0x8001, 2);
    guest.console.clock.advance(40500000);
    CHECK_EQ(guest.bus().read(kStreaming + 8, 4), 48042u);
}

TEST_MAIN_BEGIN
RUN(everything_at_its_place);
RUN(the_small_programs_are_there);
RUN(a_track_of_the_disc);
RUN(without_a_sink_of_ones_own);
TEST_MAIN_END
