// Everything at once, reduced to one number: four voices over made-up blocks with loops and ends in them, one bent by the one before, one with noise, sweeps in all volumes, keys going on and off, a room on top.
// The number does not come from this code: a port of the same rules to a language whose integers have no size gave it, the one that also went through the levels that were read on consoles. It holds on every host.
#include <cstdint>

#include "nue_legacy/spu/reverb.hpp"
#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"
#include "spu_memory.hpp"
#include "spu_room.hpp"

using namespace nue::legacy::spu;
using namespace spu_test;

TEST_CASE(a_scene_has_the_same_bits_everywhere) {
    Memory memory(0x10000);
    uint32_t random = 2026;
    for (uint8_t& byte : memory.bytes) byte = uint8_t((random = random * 1664525u + 1013904223u) >> 24);
    for (uint32_t block = 0; block < 0x10000; block += 16) {
        const uint32_t header = memory.bytes[block], flags = memory.bytes[block + 1];
        memory.bytes[block] = uint8_t((header % 5) << 4 | (header / 5) % 13);
        memory.bytes[block + 1] = uint8_t(flags < 40 ? 4 : flags < 60 ? 3 : flags < 64 ? 1 : 0);
    }
    for (uint32_t at = 0xC000; at < 0x10000; ++at) memory.bytes[at] = 0;

    static constexpr struct { uint32_t start; uint16_t pitch, adsr1, adsr2, left, right; } kVoices[4] = {
        {0x0400, 0x0F31, 0x1A8B, 0x4D4C, 0x3FFF, 0x8024}, {0x1230, 0x0207, 0xA14D, 0x8A2B, 0xE031, 0x2345}, {0x4448, 0x1A5C, 0x00FF, 0x1FC0, 0xD02E, 0xB035}, {0x3000, 0x3123, 0x8E37, 0xCB6E, 0x5432, 0xC029}};
    Voice voices[4];
    for (unsigned i = 0; i < 4; ++i) {
        voices[i].start = kVoices[i].start;
        voices[i].pitch = kVoices[i].pitch;
        voices[i].envelope.set(kVoices[i].adsr1, kVoices[i].adsr2);
        voices[i].left.set(kVoices[i].left);
        voices[i].right.set(kVoices[i].right);
    }
    Noise noise;
    noise.set_clock(0x32);
    Reverb reverb;
    reverb.set_area(0xC000, 0x10000);
    small_room().apply(reverb);

    uint32_t hash = 0x811C9DC5;
    const auto add = [&](int32_t value) { hash = (hash ^ uint32_t(value)) * 0x01000193u; };
    for (uint32_t now = 0; now < 20000; ++now) {
        for (unsigned i = 0; i < 4; ++i) {
            if (now % 3000 == 100 * i) voices[i].key_on();
            if (now % 3000 == 1900 + 200 * i) voices[i].key_off();
        }
        const int16_t noise_level = noise.step();
        int32_t left = 0, right = 0;
        for (unsigned i = 0; i < 4; ++i) {
            const int16_t before = i == 0 ? int16_t(0) : voices[i - 1].output();
            const int32_t sample = voices[i].step(memory, i == 2 ? &before : nullptr, i == 3 && now % 1000 < 300 ? &noise_level : nullptr);
            left += scale(sample, voices[i].left.level());
            right += scale(sample, voices[i].right.level());
            voices[i].left.step();
            voices[i].right.step();
        }
        int32_t wet_left = 0, wet_right = 0;
        reverb.step(memory, true, clip16(left), clip16(right), &wet_left, &wet_right);
        add(clip16(left + scale(wet_left, 0x5000)));
        add(clip16(right + scale(wet_right, 0x5000)));
        memory.log.clear();
    }
    for (const Voice& voice : voices) {
        add(int32_t(voice.address()));
        add(int32_t(voice.loop));
        add(voice.left.level());
        add(voice.right.level());
        add(voice.envelope.level());
    }
    for (uint32_t at = 0xC000; at < 0x10000; at += 2) add(memory.peek(at));
    CHECK_EQ(hash, 0x382E8B6Fu);
}

TEST_MAIN_BEGIN
    RUN(a_scene_has_the_same_bits_everywhere);
TEST_MAIN_END
