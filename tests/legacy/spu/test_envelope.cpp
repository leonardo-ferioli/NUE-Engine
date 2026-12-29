// The envelope generator: how long each phase takes for given registers, by a formula and sample by sample against the rule written a second time; the levels that consoles were seen to go through; what is
// special at the ends: the knee of the exponential rise, the fall past zero, the rate that never steps, the count that all voices share.
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"
#include "spu_rate_rule.hpp"

using namespace nue::legacy::spu;
using namespace spu_test;
using Phase = Envelope::Phase;

namespace {

uint16_t attack(int shift, int step, bool exponential, int decay_shift, int sustain_level) {
    return uint16_t((exponential ? 0x8000 : 0) | (shift << 10) | (step << 8) | (decay_shift << 4) | sustain_level);
}
uint16_t sustain(int shift, int step, bool decrease, bool exponential, int release_shift, bool release_exponential) {
    return uint16_t((exponential ? 0x8000 : 0) | (decrease ? 0x4000 : 0) | (shift << 8) | (step << 6) | (release_exponential ? 0x20 : 0) | release_shift);
}
constexpr uint16_t kFrozen = 0x1FDF;                   // sustain and release that never step

// Steps until the envelope is at `level`, or `most`.
uint32_t samples_to(Envelope& envelope, int level, uint32_t most) {
    uint32_t n = 0;
    while (n < most) {
        ++n;
        if (envelope.step() == level) return n;
    }
    return 0;
}

// An envelope that has done `samples` steps and sits in its sustain at `level`, with the registers given.
Envelope in_sustain(int level, uint16_t adsr2, uint32_t samples) {
    Envelope envelope;
    envelope.set(attack(0, 0, false, 0, 15), kFrozen);
    envelope.key_on();
    for (uint32_t i = 0; i < samples; ++i) envelope.step();
    envelope.set(envelope.adsr1(), adsr2);
    envelope.set_level(int16_t(level));
    return envelope;
}

}  // namespace

// A linear attack: ceil(0x7FFF / step) steps, one every `period` samples, the first one half a period in.
TEST_CASE(linear_attack_takes_the_time_of_the_formula) {
    for (int shift = 0; shift <= 15; ++shift) {
        for (int step = 0; step < 4; ++step) {
            const uint32_t amount = uint32_t(7 - step) << (shift < 11 ? 11 - shift : 0), period = shift > 11 ? 1u << (shift - 11) : 1;
            const uint32_t steps = (0x7FFF + amount - 1) / amount, expected = period / 2 + (steps - 1) * period + 1;
            Envelope envelope;
            envelope.set(attack(shift, step, false, 15, 15), kFrozen);
            envelope.key_on();
            CHECK_EQ(int(envelope.phase()), int(Phase::attack));
            CHECK_EQ(samples_to(envelope, 0x7FFF, expected + 10), expected);
        }
    }
}

// The exponential one is a line up to 0x6000 and one of a quarter of the slope from there.
TEST_CASE(exponential_attack_bends_at_the_knee) {
    for (int shift = 0; shift < 10; ++shift) {
        const uint32_t amount = 7u << (11 - shift), first = (0x6000 + amount - 1) / amount;
        const uint32_t second = (0x7FFF - first * amount + amount / 4 - 1) / (amount / 4);
        Envelope envelope;
        envelope.set(attack(shift, 0, true, 15, 15), kFrozen);
        envelope.key_on();
        CHECK_EQ(samples_to(envelope, 0x7FFF, 100000), first + second);
    }
}

TEST_CASE(attack_follows_the_rule_on_every_sample) {
    for (int curve = 0; curve < 2; ++curve) {
        for (int shift = 0; shift <= 14; ++shift) {
            for (int step = 0; step < 4; ++step) {
                Envelope envelope;
                envelope.set(attack(shift, step, curve != 0, 15, 15), kFrozen);
                envelope.key_on();
                int level = 0, wrong = 0;
                for (uint32_t now = 0; level < 0x7FFF; ++now) {
                    level = follow({shift, step, false, curve != 0, false}, level, now);
                    wrong += envelope.step() != level;
                    wrong += envelope.level() != level;
                }
                CHECK_EQ(wrong, 0);
            }
        }
    }
}

// Down to the first level whose upper four bits are the sustain level or less: every step takes away 1 / 2^(shift + 1) of the level, rounded up, and from shift 11 on 1 / 4096 every so many samples.
TEST_CASE(decay_stops_at_the_sustain_level) {
    for (int shift = 0; shift < 16; ++shift) {
        for (int target = 0; target < 16; ++target) {
            Envelope envelope;
            envelope.set(attack(0, 0, false, shift, target), kFrozen);
            envelope.key_on();
            for (int i = 0; i < 3; ++i) envelope.step();
            CHECK_EQ(envelope.level(), 0x7FFF);
            const int part = 1 << ((shift < 11 ? shift : 11) + 1);
            const uint32_t period = shift > 11 ? 1u << (shift - 11) : 1;
            int level = 0x7FFF;
            uint64_t now = 3;
            do {
                now = next_step(now, period) + 1;
                level -= (level + part - 1) / part;
            } while ((level >> 11) > target);
            // Not there a sample before, there on time, and still there later.
            for (uint64_t i = 3; i + 1 < now; ++i) envelope.step();
            CHECK(envelope.level() > level);
            CHECK(envelope.phase() != Phase::sustain);
            CHECK_EQ(envelope.step(), level);
            for (int i = 0; i < 100; ++i) envelope.step();
            CHECK_EQ(envelope.level(), level);
            CHECK_EQ(int(envelope.phase()), int(Phase::sustain));
        }
    }
}

TEST_CASE(sustain_goes_both_ways_on_both_curves) {
    static constexpr int kLevels[] = {0x7FFF, 0x6000, 0x5FFF, 0x2222, 0x0101, 1};
    for (int mode = 0; mode < 4; ++mode) {
        const bool decrease = (mode & 1) != 0, exponential = (mode & 2) != 0;
        for (int shift = 0; shift < 32; ++shift) {
            for (int step = 0; step < 4; ++step) {
                for (int start : kLevels) {
                    Envelope envelope = in_sustain(start, sustain(shift, step, decrease, exponential, 31, false), 20);
                    int level = start, wrong = 0;
                    for (uint32_t now = 20; now < 900; ++now) {
                        level = follow({shift, step, decrease, exponential, false}, level, now);
                        wrong += envelope.step() != level;
                    }
                    CHECK_EQ(wrong, 0);
                    CHECK_EQ(int(envelope.phase()), int(Phase::sustain));
                }
            }
        }
    }
}

// ceil(level / step) steps, and one sample more when the last of them went past zero.
TEST_CASE(linear_release_takes_the_time_of_the_formula) {
    static constexpr int kLevels[] = {0x7FFF, 0x4000, 0x2222, 8, 1};
    for (int shift = 0; shift <= 16; ++shift) {
        for (int start : kLevels) {
            const int amount = 8 << (shift < 11 ? 11 - shift : 0);
            const uint32_t period = shift > 11 ? 1u << (shift - 11) : 1;
            const int steps = (start + amount - 1) / amount;
            const uint64_t last = next_step(77, period) + uint64_t(steps - 1) * period + (start % amount != 0 ? 1 : 0);
            Envelope envelope = in_sustain(start, uint16_t(0x1FC0 | shift), 77);
            envelope.key_off();
            CHECK_EQ(int(envelope.phase()), int(Phase::release));
            int wrong = 0;
            for (uint64_t now = 77; now < last; ++now) {
                envelope.step();
                wrong += envelope.phase() != Phase::release || envelope.level() == 0;
            }
            CHECK_EQ(wrong, 0);
            CHECK_EQ(envelope.step(), 0);
            CHECK_EQ(int(envelope.phase()), int(Phase::off));
        }
    }
}

// Half of the level, rounded up, is taken away in every sample at shift 0: 4369 is 0x1111.
TEST_CASE(exponential_release_halves) {
    static constexpr int kLevels[] = {4369, 2184, 1092, 546, 273, 136, 68, 34, 17, 8, 4, 2, 1, 0};
    Envelope envelope = in_sustain(0x2222, 0x1FE0, 20);
    envelope.key_off();
    for (int level : kLevels) CHECK_EQ(envelope.step(), level);
    CHECK_EQ(int(envelope.phase()), int(Phase::off));
}

// What consoles show in the level register, worked out by hand from the rule: -8 << 11 in a sample is more than what is left, so the sound is inverted for one sample.
TEST_CASE(a_linear_fall_passes_zero_for_one_sample) {
    Envelope envelope = in_sustain(0x2222, 0x1FC0, 20);
    envelope.key_off();
    CHECK_EQ(envelope.step(), 0x2222 - 0x4000);
    CHECK_EQ(int(envelope.phase()), int(Phase::release));
    CHECK_EQ(envelope.step(), 0);
    CHECK_EQ(int(envelope.phase()), int(Phase::off));

    envelope = in_sustain(0x0010, sustain(14, 2, true, false, 31, false), 20);      // -6 every eighth sample
    std::vector<int> seen;
    int last = 0x0010;
    for (int i = 0; i < 40; ++i) {
        const int level = envelope.step();
        if (level != last) seen.push_back(level);
        last = level;
    }
    CHECK(seen == std::vector<int>({10, 4, -2, 0}));

    // At or below zero a fall is at zero with the next sample, at the rate that never steps too.
    envelope = in_sustain(-0x2222, sustain(31, 3, true, false, 31, false), 20);
    CHECK_EQ(envelope.step(), 0);
}

// An attack at rate 0, and a decay at shift 8: 64 units a sample at first, 63 from 0x7E00 on, 62 from 0x7C00 on; it holds at the first level below 0x7800.
TEST_CASE(the_levels_of_a_decay_by_hand) {
    std::vector<int> expected = {0x3800, 0x7000, 0x7FFF};
    int level = 0x7FFF;
    while (level > 0x7E00) expected.push_back(level -= 64);
    while (level > 0x7C00) expected.push_back(level -= 63);
    while (level >= 0x7800) expected.push_back(level -= level > 0x7A00 ? 62 : 61);
    Envelope envelope;
    envelope.set(attack(0, 0, false, 8, 14), kFrozen);
    envelope.key_on();
    int wrong = 0;
    for (int value : expected) wrong += envelope.step() != value;
    CHECK_EQ(wrong, 0);
    for (int i = 0; i < 50; ++i) CHECK_EQ(envelope.step(), expected.back());
}

// The highest sustain level lets the slowest decay take one step, wherever that is in its 16 samples.
TEST_CASE(the_top_is_held_until_the_first_step_of_the_decay) {
    for (uint32_t before = 0; before < 16; ++before) {
        Envelope envelope;
        envelope.set(attack(0, 0, false, 15, 15), kFrozen);
        for (uint32_t i = 0; i < before; ++i) envelope.step();
        envelope.key_on();
        for (int i = 0; i < 3; ++i) envelope.step();
        uint32_t now = before + 3;
        while (envelope.step() == 0x7FFF && now < 100) ++now;
        CHECK_EQ(now % 16, 8u);
        CHECK_EQ(envelope.level(), 0x7FF7);
        for (int i = 0; i < 100; ++i) envelope.step();
        CHECK_EQ(envelope.level(), 0x7FF7);
    }
}

TEST_CASE(voices_step_on_the_same_samples) {
    // A step of 7 every 32 samples; the second envelope starts later, by less than a period, and by more than one.
    for (uint32_t later : {1u, 5u, 11u, 31u, 45u}) {
        Envelope one, two;
        one.set(attack(16, 0, false, 0, 15), kFrozen);
        two.set(attack(16, 0, false, 0, 15), kFrozen);
        one.key_on();
        int steps = 0;
        for (uint32_t now = 0; now < 32 * 20; ++now) {
            if (now == later) two.key_on();
            const int one_before = one.level(), two_before = two.level();
            one.step();
            two.step();
            CHECK_EQ(one.level() != one_before, now % 32 == 16);
            if (now >= later) CHECK_EQ(two.level() != two_before, now % 32 == 16);
            steps += two.level() != two_before;
        }
        CHECK_EQ(two.level(), 7 * steps);
    }
}

// The shifts from 26 up all step every 32768 samples; above the knee the two slowest exponential ones overflow and step every 32 and every 64.
TEST_CASE(the_slowest_rates) {
    for (int shift : {26, 29, 31}) {
        Envelope envelope = in_sustain(100, sustain(shift, 1, false, false, 31, false), 20);
        for (uint32_t now = 20; now < 16384; ++now) envelope.step();
        CHECK_EQ(envelope.level(), 100);
        CHECK_EQ(envelope.step(), 106);
        for (uint32_t now = 16385; now < 49152; ++now) envelope.step();
        CHECK_EQ(envelope.level(), 106);
        CHECK_EQ(envelope.step(), 112);
    }
    Envelope envelope;
    envelope.set(attack(30, 0, true, 0, 15), kFrozen);
    envelope.key_on();
    envelope.set_level(0x7000);
    for (int i = 0; i < 320; ++i) envelope.step();
    CHECK_EQ(envelope.level(), 0x7000 + 10 * 7);
    envelope.set(attack(31, 1, true, 0, 15), kFrozen);
    for (int i = 0; i < 640; ++i) envelope.step();
    CHECK_EQ(envelope.level(), 0x7000 + 10 * 7 + 10 * 6);
}

TEST_CASE(a_rate_of_all_ones_never_steps) {
    Envelope envelope;
    envelope.set(attack(31, 3, false, 0, 15), kFrozen);
    envelope.key_on();
    for (int i = 0; i < 70000; ++i) envelope.step();
    CHECK_EQ(envelope.level(), 0);
    CHECK_EQ(int(envelope.phase()), int(Phase::attack));
    envelope = in_sustain(0x1234, kFrozen, 20);
    envelope.key_off();
    for (int i = 0; i < 70000; ++i) envelope.step();
    CHECK_EQ(envelope.level(), 0x1234);
    CHECK_EQ(int(envelope.phase()), int(Phase::release));
}

TEST_CASE(key_off_works_from_every_phase) {
    Envelope envelope;
    envelope.set(attack(4, 0, false, 5, 3), sustain(9, 0, true, false, 5, false));
    for (int samples : {1, 20, 60, 200}) {
        envelope.key_on();
        CHECK_EQ(envelope.level(), 0);
        for (int i = 0; i < samples; ++i) envelope.step();
        CHECK_EQ(int(envelope.phase()), int(samples <= 20 ? Phase::attack : samples == 60 ? Phase::decay : Phase::sustain));
        const int level = envelope.level();
        envelope.key_off();
        CHECK_EQ(envelope.step(), level - (8 << 6));
        for (int i = 0; i < 70; ++i) envelope.step();
        CHECK_EQ(int(envelope.phase()), int(Phase::off));
        CHECK_EQ(envelope.level(), 0);
    }
}

TEST_CASE(new_registers_count_at_once_and_read_back) {
    Envelope envelope = in_sustain(0x1000, kFrozen, 20);
    CHECK_EQ(envelope.step(), 0x1000);
    envelope.set(0x1234, sustain(11, 2, false, false, 31, false));
    CHECK_EQ(envelope.adsr1(), 0x1234);
    CHECK_EQ(envelope.adsr2(), 0x0B9F);
    CHECK_EQ(envelope.step(), 0x1005);
}

// A level written to the register: the envelope goes on from there. After a release has ended it is heard and fades again; after stop() only a key on helps.
TEST_CASE(written_levels) {
    Envelope envelope = in_sustain(0x4000, 0x1FCB, 20);                               // release: -8 in every sample
    CHECK_EQ(envelope.step(), 0x4000);
    envelope.set_level(16);
    envelope.key_off();
    CHECK_EQ(envelope.step(), 8);
    CHECK_EQ(envelope.step(), 0);
    CHECK_EQ(int(envelope.phase()), int(Phase::off));
    envelope.set_level(0x0020);
    CHECK_EQ(int(envelope.phase()), int(Phase::release));
    CHECK_EQ(envelope.step(), 0x18);
    envelope.stop();
    CHECK_EQ(envelope.level(), 0);
    envelope.set_level(0x7000);
    CHECK_EQ(envelope.step(), 0);
    CHECK_EQ(envelope.level(), 0);
    envelope.key_off();
    CHECK_EQ(envelope.step(), 0);
    CHECK_EQ(int(envelope.phase()), int(Phase::off));
    envelope.key_on();
    CHECK(envelope.step() > 0);

    // The compare with the sustain level leaves the sign out: 0xAFFF has 5 in those four bits and goes to a rising sustain, 0xB000 has 6 and falls to zero.
    envelope.set(attack(0, 0, false, 0, 5), sustain(11, 0, false, false, 31, false));
    envelope.key_on();
    for (int i = 0; i < 3; ++i) envelope.step();
    CHECK_EQ(envelope.level(), 0x7FFF);
    envelope.step();
    CHECK_EQ(int(envelope.phase()), int(Phase::decay));
    Envelope other = envelope;
    envelope.set_level(int16_t(-0x5001));
    CHECK_EQ(envelope.step(), -0x5001 + 7);
    other.set_level(int16_t(-0x5000));
    CHECK_EQ(other.step(), 0);
}

// While a voice waits after its key on, the count goes on and the level stays at 0, whatever is written.
TEST_CASE(waiting_keeps_the_count) {
    Envelope envelope;
    envelope.set(attack(14, 0, false, 0, 15), kFrozen);                               // a step every 8 samples
    envelope.key_on();
    for (int i = 0; i < 3; ++i) {
        envelope.set_level(0x1000);
        envelope.hold();
        CHECK_EQ(envelope.level(), 0);
    }
    CHECK_EQ(envelope.step(), 0);                                                     // sample 3
    CHECK_EQ(envelope.step(), 7);                                                     // sample 4, half of the period
}

TEST_MAIN_BEGIN
    RUN(linear_attack_takes_the_time_of_the_formula);
    RUN(exponential_attack_bends_at_the_knee);
    RUN(attack_follows_the_rule_on_every_sample);
    RUN(decay_stops_at_the_sustain_level);
    RUN(sustain_goes_both_ways_on_both_curves);
    RUN(linear_release_takes_the_time_of_the_formula);
    RUN(exponential_release_halves);
    RUN(a_linear_fall_passes_zero_for_one_sample);
    RUN(the_levels_of_a_decay_by_hand);
    RUN(the_top_is_held_until_the_first_step_of_the_decay);
    RUN(voices_step_on_the_same_samples);
    RUN(the_slowest_rates);
    RUN(a_rate_of_all_ones_never_steps);
    RUN(key_off_works_from_every_phase);
    RUN(new_registers_count_at_once_and_read_back);
    RUN(written_levels);
    RUN(waiting_keeps_the_count);
TEST_MAIN_END
