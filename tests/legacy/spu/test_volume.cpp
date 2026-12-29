// Volume registers: the fixed level, and sweeps in all eight modes against the rule written a second time, with the levels at which consoles were seen to stop.
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"
#include "spu_rate_rule.hpp"

using namespace nue::legacy::spu;
using namespace spu_test;

namespace {

uint16_t sweep(const RateBits& rate) {
    return uint16_t(0x8000 | (rate.exponential ? 0x4000 : 0) | (rate.decrease ? 0x2000 : 0) | (rate.inverted ? 0x1000 : 0) | (rate.shift << 2) | rate.step);
}

// A volume that stands at `level` (even) after one step.
Volume standing_at(int level) {
    Volume volume;
    volume.set(uint16_t((level / 2) & 0x7FFF));
    volume.step();
    return volume;
}

// The next `count` levels that differ from the one before.
std::vector<int> levels(Volume volume, uint16_t value, size_t count) {
    volume.set(value);
    std::vector<int> seen;
    int last = volume.level();
    for (int i = 0; i < 5000 && seen.size() < count; ++i) {
        volume.step();
        if (volume.level() != last) seen.push_back(volume.level());
        last = volume.level();
    }
    return seen;
}

}  // namespace

TEST_CASE(a_fixed_volume_is_the_value_times_two) {
    static constexpr struct { uint16_t value; int level; } kCases[] = {{0, 0}, {1, 2}, {0x3FFF, 0x7FFE}, {0x4000, -0x8000}, {0x7FFF, -2}, {0x6000, -0x4000}};
    for (const auto& c : kCases) {
        Volume volume;
        volume.set(c.value);
        CHECK_EQ(volume.value(), c.value);
        CHECK_EQ(volume.level(), c.level);
        for (int i = 0; i < 3; ++i) volume.step();
        CHECK_EQ(volume.level(), c.level);
    }
}

TEST_CASE(sweeps_follow_the_rule_in_all_eight_modes) {
    static constexpr int kLevels[] = {-0x8000, -0x6002, -0x6000, -0x2222, -2, 0, 2, 0x2222, 0x5FFE, 0x6000, 0x7FFE};
    for (int mode = 0; mode < 8; ++mode) {
        for (int shift = 0; shift < 32; ++shift) {
            for (int step = 0; step < 4; ++step) {
                const RateBits rate{shift, step, (mode & 1) != 0, (mode & 2) != 0, (mode & 4) != 0};
                for (int start : kLevels) {
                    Volume volume = standing_at(start);
                    volume.set(sweep(rate));
                    CHECK_EQ(volume.level(), start);
                    int level = start, wrong = 0;
                    for (uint32_t now = 1; now < 600; ++now) {
                        level = follow(rate, level, now);
                        volume.step();
                        wrong += volume.level() != level;
                    }
                    CHECK_EQ(wrong, 0);
                }
            }
        }
    }
}

// By hand, in the way of the rule: shift 0 moves by 7 << 11 and 8 << 11, shift 1 by half of that.
TEST_CASE(the_ends_of_a_sweep) {
    // Down: past zero for one sample, then there.
    CHECK(levels(standing_at(0x5000), 0xA000, 2) == std::vector<int>({0x1000, -0x3000}));
    CHECK(levels(standing_at(0x5000), 0xA000, 5) == std::vector<int>({0x1000, -0x3000, 0}));
    // Down with the phase bit: from below, and past zero upwards.
    CHECK(levels(standing_at(-0x5000), 0xB000, 5) == std::vector<int>({-0x1800, 0x2000, 0}));
    // Up with the phase bit: through zero to the lowest level, a quarter as fast below -0x6000.
    CHECK(levels(standing_at(0x3000), 0x9000, 9) == std::vector<int>({-0x1000, -0x5000, -0x8000}));
    CHECK(levels(standing_at(0x3000), 0xD004, 9) == std::vector<int>({0x1000, -0x1000, -0x3000, -0x5000, -0x7000, -0x7800, -0x8000}));
    // Up: to the top.
    CHECK(levels(standing_at(0), 0x8000, 9) == std::vector<int>({0x3800, 0x7000, 0x7FFF}));
    // On the wrong side of zero a fall is over with the next sample, also at the rate that never steps.
    CHECK(levels(standing_at(-0x1000), 0xA07F, 3) == std::vector<int>({0}));
    CHECK(levels(standing_at(0x1000), 0xB07F, 3) == std::vector<int>({0}));
    CHECK(levels(standing_at(0x1000), 0xA07F, 3).empty());
    CHECK(levels(standing_at(0x1000), 0x807F, 3).empty());
}

// An exponential fall with the phase bit, from below: a step is a part of the level, rounded towards the lowest, so it stops where that part is less than one. The levels were read on consoles.
TEST_CASE(where_an_inverted_exponential_fall_stops) {
    static constexpr struct { uint16_t rate, level; } kCases[] = {{0x00, 0xFFFF}, {0x10, 0xFFE1}, {0x20, 0xFE01}, {0x28, 0xF801}, {0x2C, 0xF001}, {0x2D, 0xEDB7}, {0x2E, 0xEAAB}, {0x2F, 0xE667}, {0x30, 0xF001}, {0x34, 0xF001}};
    for (const auto& c : kCases) {
        Volume volume = standing_at(-0x8000);
        volume.set(uint16_t(0xF000 | c.rate));
        for (int i = 0; i < 200000; ++i) volume.step();
        CHECK_EQ(uint16_t(volume.level()), c.level);
    }
}

// The chip takes a fixed level with its next sample. A sweep that is written before that starts from the level that was there.
TEST_CASE(a_fixed_level_needs_a_sample) {
    Volume volume = standing_at(0x1000);
    volume.set(0x3000);
    volume.set(0x802C);                                // up by 7
    volume.step();
    CHECK_EQ(volume.level(), 0x1007);
    volume.set(0x3000);
    volume.step();
    volume.set(0x802C);
    volume.step();
    CHECK_EQ(volume.level(), 0x6007);
}

// A sweep and an envelope of the same rate step in the same sample, whenever each was started.
TEST_CASE(a_sweep_shares_the_count_of_the_envelopes) {
    Volume volume;
    Envelope envelope;
    envelope.set(uint16_t(17 << 10), 0x1FDF);          // a step every 64 samples
    for (uint32_t now = 0; now < 640; ++now) {
        if (now == 5) envelope.key_on();
        if (now == 50) volume.set(uint16_t(0x8000 | (17 << 2)));
        const int before = volume.level(), envelope_before = envelope.level();
        volume.step();
        envelope.step();
        CHECK_EQ(envelope.level() != envelope_before, now % 64 == 32);
        CHECK_EQ(volume.level() != before, now % 64 == 32 && now > 50);
    }
}

TEST_MAIN_BEGIN
    RUN(a_fixed_volume_is_the_value_times_two);
    RUN(sweeps_follow_the_rule_in_all_eight_modes);
    RUN(the_ends_of_a_sweep);
    RUN(where_an_inverted_exponential_fall_stops);
    RUN(a_fixed_level_needs_a_sample);
    RUN(a_sweep_shares_the_count_of_the_envelopes);
TEST_MAIN_END
