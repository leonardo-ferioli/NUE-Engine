// A voice as a whole: a tone at four pitches, the loop flags, what it reads and when, the start of a note, pitch modulation, noise. The moments are the ones measured on consoles, written as the formula they follow.
#include <cmath>
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"
#include "spu_encoder.hpp"
#include "spu_memory.hpp"

using namespace nue::legacy::spu;
using namespace spu_test;

namespace {

constexpr int kHeld = 0x7FF7;                          // where the envelope of note() stands from its first sixteen samples on

Voice note(uint32_t start, uint16_t pitch) {
    Voice voice;
    voice.start = start;
    voice.pitch = pitch;
    voice.envelope.set(kHoldAdsr1, kHoldAdsr2);
    voice.key_on();
    return voice;
}

// Which flat block (Memory::flat) an output sample comes from, with the envelope at kHeld: a steady sound of value * 0x1000 comes out 255/256 as loud.
int value_heard(int16_t output) { return int(std::lround(output / 4080.0)); }

// What is heard of four samples that the caller decoded by hand.
int heard(int a, int b, int c, int d, unsigned fraction, int level) {
    const int16_t four[4] = {int16_t(a), int16_t(b), int16_t(c), int16_t(d)};
    return scale(interpolate(four, fraction), level);
}

size_t blocks_read(const Memory& memory) {
    size_t n = 0;
    for (const Access& access : memory.log) n += access.kind == 'b';
    return n;
}

}  // namespace

// A loop of 224 samples with seven waves in it: one wave takes 32 samples of the sound.
TEST_CASE(a_tone_has_the_period_of_its_pitch) {
    constexpr double kAmplitude = 12000;
    Memory memory(0x1000);
    memory.put(0x100, encode(sine(224, 32, kAmplitude), true));
    static constexpr struct { uint16_t pitch; uint32_t period; } kCases[] = {{0x0800, 64}, {0x1000, 32}, {0x2000, 16}, {0x0400, 128}};
    for (const auto& c : kCases) {
        Voice voice = note(0x100, c.pitch);
        for (int i = 0; i < 40; ++i) voice.step(memory, nullptr, nullptr);
        std::vector<uint32_t> rising;
        int before = voice.output(), highest = 0, lowest = 0;
        double worst = 0;
        // 71 waves: the seventy-first begins exactly seventy periods after the first.
        for (uint32_t now = 40; rising.size() < 71 && now < 72 * c.period + 40; ++now) {
            const int output = voice.step(memory, nullptr, nullptr);
            if (before < 0 && output >= 0) rising.push_back(now);
            before = output;
            highest = output > highest ? output : highest;
            lowest = output < lowest ? output : lowest;
            // Where in the wave this sample is: the sound runs from the third of the four silent samples on, and the filter's middle is on the second of its four samples.
            const double place = double(now - 2) * c.pitch / 0x1000 + 1;
            const double ideal = kAmplitude * std::sin(6.283185307179586 * place / 32);
            worst = std::fmax(worst, std::fabs(output - ideal));
        }
        CHECK_EQ(rising.size(), size_t(71));
        if (rising.size() < 71) continue;
        CHECK_EQ(rising.back() - rising.front(), 70 * c.period);
        // The filter takes one part in a hundred of a tone this low, and four bits for a sample leave an error of a few parts in a hundred.
        CHECK(highest > 0.94 * kAmplitude && highest < 1.05 * kAmplitude);
        CHECK(-lowest > 0.94 * kAmplitude && -lowest < 1.05 * kAmplitude);
        CHECK(worst < 0.07 * kAmplitude);
        CHECK(voice.ended());
        CHECK_EQ(voice.loop, 0x100u);
    }
}

// Blocks 1 2 3 4 5, a loop start in the second, end and repeat in the fifth.
TEST_CASE(a_loop_goes_back_to_its_start) {
    Memory memory(0x1000);
    static constexpr uint8_t kFlags[] = {0, 4, 2, 0, 3};
    for (uint32_t i = 0; i < 5; ++i) memory.flat(0x200 + 16 * i, kFlags[i], int(i) + 1);
    Voice voice = note(0x200, 0x1000);
    voice.loop = 0x700;
    for (int i = 0; i < 2; ++i) voice.step(memory, nullptr, nullptr);                  // the third step is at sample 0 of the sound
    std::vector<int> middle;
    for (int now = 0; now < 28 * 11; ++now) {
        const int16_t output = voice.step(memory, nullptr, nullptr);
        if (now % 28 == 18) middle.push_back(value_heard(output));
        // The end is seen when the last four samples of the block are read: when the sound is seventeen samples into it.
        CHECK_EQ(voice.ended(), now >= 4 * 28 + 17);
    }
    CHECK(middle == std::vector<int>({1, 2, 3, 4, 5, 2, 3, 4, 5, 2, 3}));
    CHECK_EQ(voice.loop, 0x210u);
    CHECK_EQ(int(voice.envelope.phase()), int(Envelope::Phase::sustain));
    voice.clear_ended();
    CHECK(!voice.ended());
    voice.key_on();
    CHECK(!voice.ended());
}

// An end without a repeat: the envelope is at 0 at once, the voice goes to `loop` all the same, and only a key on brings it back.
TEST_CASE(an_end_without_repeat_is_silent) {
    Memory memory(0x1000);
    memory.flat(0x200, 0, 5);
    memory.flat(0x210, 1, 6);
    memory.flat(0x220, 0, 7);
    memory.flat(0x400, 7, 3);
    Voice voice = note(0x200, 0x1000);
    voice.loop = 0x400;
    int last_heard = -1;
    for (int now = -2; now < 200; ++now) {
        if (voice.step(memory, nullptr, nullptr) != 0) last_heard = now;
    }
    CHECK_EQ(last_heard, 28 + 16);                     // of the block's last twelve samples only the first four begin to be heard
    CHECK(voice.ended());
    CHECK_EQ(int(voice.envelope.phase()), int(Envelope::Phase::off));
    CHECK_EQ(voice.address(), 0x400u);                 // a block that is its own loop
    voice.envelope.set_level(0x4000);
    CHECK_EQ(voice.step(memory, nullptr, nullptr), 0);
    voice.key_on();
    for (int i = 0; i < 40; ++i) voice.step(memory, nullptr, nullptr);
    CHECK(voice.output() != 0);
}

// Only bits 0 to 2 are flags: 0xF8 is a block like any other, 0xF9 ends.
TEST_CASE(the_other_flag_bits_do_nothing) {
    Memory memory(0x1000);
    memory.flat(0x200, 0xF8, 1);
    memory.flat(0x210, 0xFA, 2);
    memory.flat(0x220, 0xFB, 3);
    Voice voice = note(0x200, 0x1000);
    voice.loop = 0x210;
    std::vector<int> middle;
    for (int now = -2; now < 28 * 5; ++now) {
        const int16_t output = voice.step(memory, nullptr, nullptr);
        if (now >= 0 && now % 28 == 18) middle.push_back(value_heard(output));
    }
    CHECK(middle == std::vector<int>({1, 2, 3, 2, 3}));
}

TEST_CASE(a_written_loop_address_stays) {
    Memory memory(0x1000);
    memory.flat(0x200, 4, 1);
    memory.flat(0x210, 4, 2);
    memory.flat(0x220, 3, 3);
    memory.flat(0x400, 7, 6);
    Voice voice = note(0x200, 0x1000);
    // Before the voice has read its first block for the third time a write is lost.
    voice.step(memory, nullptr, nullptr);
    voice.loop = 0x400;
    voice.loop_written = true;
    voice.step(memory, nullptr, nullptr);
    CHECK_EQ(voice.loop, 0x200u);
    CHECK(!voice.loop_written);
    voice.step(memory, nullptr, nullptr);
    voice.loop = 0x400;
    voice.loop_written = true;
    for (int i = 0; i < 28 * 3 + 20; ++i) voice.step(memory, nullptr, nullptr);
    CHECK_EQ(voice.loop, 0x400u);
    CHECK_EQ(value_heard(voice.output()), 6);
    // The next note is free again.
    voice.key_on();
    CHECK(!voice.loop_written);
    CHECK_EQ(voice.loop, 0x400u);
    for (int i = 0; i < 40; ++i) voice.step(memory, nullptr, nullptr);
    CHECK_EQ(voice.loop, 0x210u);
}

// With j the samples since the first step of the attack: halfword G of a note (seven in a block) is read when (j + 1) * pitch / 0x1000 reaches 4 G - 8. The end counts with the last halfword of its block, the
// loop start with the first one, the second half of the block with the fourth.
TEST_CASE(a_voice_reads_ahead) {
    for (uint32_t pitch : {0x0100u, 0x0155u, 0x0400u, 0x1000u, 0x1777u, 0x2000u}) {
        for (uint8_t end : {uint8_t(1), uint8_t(3)}) {
            Memory memory(0x1000);
            memory.flat(0x200, 0, 1);
            memory.flat(0x210, 4, 1);
            memory.flat(0x220, 0, 1);
            memory.flat(0x230, end, 1);
            const auto when = [&](uint32_t halfword) { return ((4 * halfword - 8) * 0x1000 + pitch - 1) / pitch - 1; };
            Voice voice = note(0x200, uint16_t(pitch));
            for (int i = 0; i < 4; ++i) voice.step(memory, nullptr, nullptr);
            uint32_t loop = 0, ended = 0, silent = 0, first_half[5] = {}, second_half[5] = {};
            const uint32_t last = when(28) + 20;
            for (uint32_t j = 0; j < last; ++j) {
                memory.log.clear();
                const int16_t output = voice.step(memory, nullptr, nullptr);
                CHECK(memory.log.size() <= 1);
                if (!memory.log.empty()) {
                    const Access access = memory.log[0];
                    uint32_t& at = (access.kind == 'b' ? first_half : second_half)[(access.address - 0x200) / 16];
                    if (at == 0) at = j;               // after the end it goes back to block 1
                }
                if (loop == 0 && voice.loop == 0x210) loop = j;
                if (ended == 0 && voice.ended()) ended = j;
                if (silent == 0 && output == 0) silent = j;
            }
            for (uint32_t block = 1; block < 4; ++block) {
                CHECK_EQ(first_half[block], when(7 * block));
                CHECK_EQ(second_half[block], when(7 * block + 3));
            }
            CHECK_EQ(loop, when(7));
            CHECK_EQ(ended, when(27));
            CHECK_EQ(silent, end == 1 ? when(27) : 0u);
        }
    }
    CHECK_EQ(((4 * 7 - 8) * 0x1000) / 0x100 - 1, 319);     // the example that was measured: block 1 at a pitch of 0x100
}

// The envelope only decides what is heard. A voice that was never keyed on, or whose release is over, walks through memory at its pitch.
TEST_CASE(a_voice_that_is_off_still_reads) {
    Memory memory(0x10000);
    Voice never;
    never.pitch = 0x1000;
    for (int i = 0; i < 2800; ++i) CHECK_EQ(never.step(memory, nullptr, nullptr), 0);
    CHECK(blocks_read(memory) >= 100 && blocks_read(memory) <= 101);
    CHECK(never.address() >= 100 * 16 && never.address() <= 101 * 16);

    Memory other(0x10000);
    other.flat(0x1F0, 4, 0);
    Voice voice = note(0x100, 0x1000);
    voice.envelope.set(kHoldAdsr1, 0x1FC0);            // the release is over with its third step
    for (int i = 0; i < 10; ++i) voice.step(other, nullptr, nullptr);
    voice.key_off();
    for (int i = 0; i < 3; ++i) voice.step(other, nullptr, nullptr);
    CHECK_EQ(int(voice.envelope.phase()), int(Envelope::Phase::off));
    other.log.clear();
    for (int i = 0; i < 28 * 20; ++i) CHECK_EQ(voice.step(other, nullptr, nullptr), 0);
    CHECK_EQ(blocks_read(other), size_t(20));
    CHECK_EQ(voice.loop, 0x1F0u);                      // a loop start that it passes still counts

    // Without a pitch it stands still and leaves memory alone.
    voice.pitch = 0;
    for (int i = 0; i < 4; ++i) voice.step(other, nullptr, nullptr);
    other.log.clear();
    for (int i = 0; i < 1000; ++i) voice.step(other, nullptr, nullptr);
    CHECK(other.log.empty());
}

// Four samples of silence, the first block read in each of the first three; then the attack, with the sound two samples in.
TEST_CASE(a_note_begins_after_four_samples) {
    Memory memory(0x1000);
    memory.flat(0x200, 0, 0);
    memory.flat(0x300, 4, 0);
    static constexpr uint8_t kSounds[] = {0x21, 0x43, 0x65, 0x07};                     // 1 2 3 4 5 6 7 0, times 0x1000
    for (uint32_t i = 0; i < 4; ++i) memory.bytes[0x302 + i] = kSounds[i];
    Voice voice;
    voice.start = 0x200;
    voice.pitch = 0x1000;
    voice.envelope.set(kHoldAdsr1, kHoldAdsr2);
    voice.key_on();
    CHECK_EQ(voice.step(memory, nullptr, nullptr), 0);
    CHECK_EQ(voice.step(memory, nullptr, nullptr), 0);
    voice.start = 0x300;                               // still counts
    CHECK_EQ(voice.step(memory, nullptr, nullptr), 0);
    voice.start = 0x400;                               // does not
    voice.envelope.set_level(0x7000);                  // is lost
    CHECK_EQ(voice.step(memory, nullptr, nullptr), 0);
    CHECK_EQ(voice.loop, 0x300u);
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(0x3000, 0x4000, 0x5000, 0x6000, 0, 0x3800));
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(0x4000, 0x5000, 0x6000, 0x7000, 0, 0x7000));
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(0x5000, 0x6000, 0x7000, 0, 0, 0x7FFF));
    CHECK(memory.log.size() >= 3 && memory.log[0] == (Access{'b', 0x200}) && memory.log[1] == (Access{'b', 0x200}) && memory.log[2] == (Access{'b', 0x300}));

    // A mixer in software: no silence, and the sound from its first sample, here at three quarters of the pitch.
    Voice at_once;
    at_once.start = 0x300;
    at_once.pitch = 0x0C00;
    at_once.key_on_delay = 0;
    at_once.envelope.set(kHoldAdsr1, kHoldAdsr2);
    at_once.key_on();
    memory.log.clear();
    CHECK_EQ(at_once.step(memory, nullptr, nullptr), heard(0x1000, 0x2000, 0x3000, 0x4000, 0, 0x3800));
    CHECK_EQ(blocks_read(memory), size_t(1));
    CHECK_EQ(at_once.step(memory, nullptr, nullptr), heard(0x1000, 0x2000, 0x3000, 0x4000, 0xC0, 0x7000));
    CHECK_EQ(at_once.step(memory, nullptr, nullptr), heard(0x2000, 0x3000, 0x4000, 0x5000, 0x80, 0x7FFF));

    // A key off in the silence: nothing is ever heard.
    voice.start = 0x300;
    voice.key_on();
    voice.step(memory, nullptr, nullptr);
    voice.key_off();
    for (int i = 0; i < 20; ++i) CHECK_EQ(voice.step(memory, nullptr, nullptr), 0);
    CHECK_EQ(int(voice.envelope.phase()), int(Envelope::Phase::off));
}

// The decoder goes on from the last two samples that the voice read, also across a key on: only a block with filter 0 begins clean.
TEST_CASE(a_key_on_keeps_the_decoder) {
    Memory memory(0x1000);
    memory.flat(0x200, 4, 4);
    memory.flat(0x210, 3, 4);
    memory.flat(0x300, 0, 0);
    memory.bytes[0x300] = 0x10;                        // each sample is 60/64 of the one before: 0x4000, then 15360, 14400, 13500, 12656 (.25)
    Voice voice = note(0x200, 0x1000);
    for (int i = 0; i < 100; ++i) voice.step(memory, nullptr, nullptr);
    voice.key_on_delay = 0;
    voice.start = 0x300;
    voice.key_on();
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(15360, 14400, 13500, 12656, 0, 0x3800));
}

// Bit 3 of an address: the last twelve samples of the block. The halfword in the middle is taken for the header of the first four of them.
TEST_CASE(an_address_in_the_middle_of_a_block) {
    Memory memory(0x1000);
    memory.flat(0x200, 0, 0);
    memory.bytes[0x208] = 0x02;                        // a shift of 2
    memory.bytes[0x209] = 0x04;                        // a loop start
    static constexpr uint8_t kSounds[] = {0x21, 0x43, 0x65, 0x07, 0x00, 0x00};
    for (uint32_t i = 0; i < 6; ++i) memory.bytes[0x20A + i] = kSounds[i];
    memory.flat(0x210, 3, 5);
    Voice voice;
    voice.start = 0x208;
    voice.pitch = 0x1000;
    voice.key_on_delay = 0;
    voice.envelope.set(kHoldAdsr1, kHoldAdsr2);
    voice.key_on();
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(0x0400, 0x0800, 0x0C00, 0x1000, 0, 0x3800));
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(0x0800, 0x0C00, 0x1000, 0x5000, 0, 0x7000));
    CHECK_EQ(voice.step(memory, nullptr, nullptr), heard(0x0C00, 0x1000, 0x5000, 0x6000, 0, 0x7FFF));
    CHECK_EQ(voice.loop, 0x200u);
    for (int i = 3; i < 12 + 14; ++i) voice.step(memory, nullptr, nullptr);
    CHECK_EQ(voice.address(), 0x210u);
    CHECK_EQ(value_heard(voice.output()), 5);
    // A loop to the middle keeps its bit: the block is entered there every time, twelve samples and the next block's 28 for each round.
    voice.loop = 0x208;
    voice.loop_written = true;
    memory.log.clear();
    for (int i = 0; i < 40 * 10; ++i) voice.step(memory, nullptr, nullptr);
    CHECK_EQ(blocks_read(memory), size_t(20));
    CHECK_EQ(voice.loop, 0x208u);
}

// The factor is (modulator + 0x8000) / 0x8000 without the lowest bit. A modulated voice sounds like one that has the resulting pitch in its register.
TEST_CASE(the_voice_before_bends_the_pitch) {
    Memory memory(0x4000);
    uint32_t random = 7;
    for (uint8_t& byte : memory.bytes) byte = uint8_t((random = random * 1664525u + 1013904223u) >> 24);
    for (uint32_t block = 0; block < 0x4000; block += 16) {
        memory.bytes[block] &= 0x4F;
        memory.bytes[block + 1] = 0;
    }
    static constexpr struct { uint16_t pitch; int16_t modulator; uint16_t same_as; } kCases[] = {
        {0x1000, 0, 0x1000}, {0x1000, 0x4000, 0x1800}, {0x1000, -0x4000, 0x0800}, {0x1000, -0x8000, 0},
        {0x1000, 0x7FFF, 0x1FFF},                      // 0x1000 * 0xFFFE / 0x8000 = 0x1FFF.8
        {0x3000, 1, 0x3000}, {0x3000, 2, 0x3000}, {0x3000, 3, 0x3000}, {0x2000, 4, 0x2001},
        {0x3000, 0x4000, 0x3FFF},                      // 0x4800, more than the fastest
        {0x5000, -0x4000, 0x2800},                     // a pitch above the fastest is there for the modulator to bring down
        {0x9000, 0x7FFF, 0x2001},                      // from 0x8000 on it counts as negative, -0x7000, and the product keeps its lowest 16 bits
        {0x9000, 0, 0x3FFF},
    };
    for (const auto& c : kCases) {
        Voice bent = note(0x100, c.pitch), plain = note(0x100, c.same_as);
        int different = 0;
        for (int i = 0; i < 3000; ++i) different += bent.step(memory, &c.modulator, nullptr) != plain.step(memory, nullptr, nullptr);
        CHECK_EQ(different, 0);
        CHECK_EQ(bent.address(), plain.address());
    }
    // Without a modulator the register is only held at the fastest.
    Voice fast = note(0x100, 0x9000), fastest = note(0x100, 0x3FFF);
    int different = 0;
    for (int i = 0; i < 3000; ++i) different += fast.step(memory, nullptr, nullptr) != fastest.step(memory, nullptr, nullptr);
    CHECK_EQ(different, 0);
    // A faster limit, as a mixer in software may have: 0x5000 is five samples for each one.
    fast.max_pitch = 0xFFFF;
    fast.pitch = 0x5000;
    memory.log.clear();
    for (int i = 0; i < 2800; ++i) fast.step(memory, nullptr, nullptr);
    CHECK(blocks_read(memory) >= 499 && blocks_read(memory) <= 501);
}

// Noise takes the place of the sound, not of the walk through memory.
TEST_CASE(noise_takes_the_place_of_the_sound) {
    Memory memory(0x1000), other(0x1000);
    memory.flat(0x200, 4, 3);
    memory.flat(0x210, 3, 3);
    other.bytes = memory.bytes;
    Voice voice = note(0x200, 0x1234), twin = note(0x200, 0x1234);
    Noise noise;
    noise.set_clock(0x3C);
    for (int i = 0; i < 500; ++i) {
        const int16_t level = noise.step();
        const int16_t output = voice.step(memory, nullptr, &level);
        twin.step(other, nullptr, nullptr);
        CHECK_EQ(output, scale(level, voice.envelope.level()));
        CHECK_EQ(output, voice.output());
    }
    CHECK_EQ(voice.envelope.level(), kHeld);
    CHECK(memory.log == other.log);
    // The product of the two lowest numbers is one more than fits.
    voice.envelope.set_level(-0x8000);
    const int16_t lowest = -0x8000;
    CHECK_EQ(voice.step(memory, nullptr, &lowest), 0x7FFF);
}

TEST_MAIN_BEGIN
    RUN(a_tone_has_the_period_of_its_pitch);
    RUN(a_loop_goes_back_to_its_start);
    RUN(an_end_without_repeat_is_silent);
    RUN(the_other_flag_bits_do_nothing);
    RUN(a_written_loop_address_stays);
    RUN(a_voice_reads_ahead);
    RUN(a_voice_that_is_off_still_reads);
    RUN(a_note_begins_after_four_samples);
    RUN(a_key_on_keeps_the_decoder);
    RUN(an_address_in_the_middle_of_a_block);
    RUN(the_voice_before_bends_the_pitch);
    RUN(noise_takes_the_place_of_the_sound);
TEST_MAIN_END
