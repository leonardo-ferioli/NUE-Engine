// The noise generator: its sequence, by hand and by its length, and the samples in which it moves for every setting of the clock.
#include <cstdint>
#include <vector>

#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"

using namespace nue::legacy::spu;

namespace {

constexpr uint8_t clock_field(int shift, int step) { return uint8_t((shift << 2) | step); }

// The samples, from 0, in which the level changes.
std::vector<uint32_t> clocks(int shift, int step, uint32_t samples) {
    Noise noise;
    noise.set_clock(clock_field(shift, step));
    std::vector<uint32_t> at;
    for (uint32_t now = 0; now < samples; ++now) {
        const int16_t before = noise.level();
        const int16_t level = noise.step();
        CHECK_EQ(level, noise.level());
        if (level != before) at.push_back(now);
    }
    return at;
}

}  // namespace

// From 1: ones come in from below until the lowest of the four bits is one, then zeros and ones by the parity.
TEST_CASE(the_first_values_by_hand) {
    static constexpr uint16_t kValues[] = {0x0003, 0x0007, 0x000F, 0x001F, 0x003F, 0x007F, 0x00FF, 0x01FF, 0x03FF, 0x07FF, 0x0FFE, 0x1FFD, 0x3FFA, 0x7FF4, 0xFFE8, 0xFFD1};
    Noise noise;
    CHECK_EQ(noise.level(), 1);
    noise.set_clock(clock_field(15, 0));
    for (uint16_t value : kValues) CHECK_EQ(uint16_t(noise.step()), value);
}

// Every value but 0xFFFF, once each, and then the same again.
TEST_CASE(the_sequence_has_65535_values) {
    Noise noise;
    noise.set_clock(clock_field(15, 3));
    std::vector<uint8_t> seen(65536);
    std::vector<int16_t> values(65535);
    for (int16_t& value : values) {
        value = noise.step();
        ++seen[uint16_t(value)];
    }
    int missing = 0;
    for (uint32_t value = 0; value < 65535; ++value) missing += seen[value] != 1;
    CHECK_EQ(missing, 0);
    CHECK_EQ(int(seen[0xFFFF]), 0);
    CHECK_EQ(noise.level(), 1);                        // where it began
    int different = 0;
    for (int16_t value : values) different += noise.step() != value;
    CHECK_EQ(different, 0);
}

// A period of 0x20000 >> shift samples has eight places. The four even ones always count; the second counts from step 1 on, the sixth from step 2 on, the fourth at step 3.
TEST_CASE(the_clock_of_every_setting) {
    static constexpr bool kPlaces[4][8] = {{true, false, true, false, true, false, true, false}, {true, true, true, false, true, false, true, false},
                                           {true, true, true, false, true, true, true, false}, {true, true, true, true, true, true, true, false}};
    for (int shift : {0, 1, 5, 9, 10, 12, 13, 14}) {
        for (int step = 0; step < 4; ++step) {
            const uint32_t period = 0x20000u >> shift;
            std::vector<uint32_t> expected;
            for (uint32_t start = 0; start < 3 * period; start += period) {
                for (uint32_t place = 0; place < 8; ++place) {
                    if (kPlaces[step][place]) expected.push_back(start + place * period / 8);
                }
            }
            const std::vector<uint32_t> found = clocks(shift, step, 3 * period);
            CHECK_EQ(found.size(), size_t(3 * (4 + step)));
            CHECK(found == expected);
        }
    }
    for (int step = 0; step < 4; ++step) CHECK_EQ(clocks(15, step, 1000).size(), size_t(1000));   // the fastest: once in every sample, and not more
}

// The clock can change while the noise runs. It does not begin again: the places are counted from the beginning.
TEST_CASE(a_new_clock_keeps_the_count) {
    Noise noise;
    noise.set_clock(clock_field(0, 0));
    for (uint32_t now = 0; now < 21; ++now) noise.step();
    noise.set_clock(clock_field(12, 0));               // a period of 32: a clock every 8 samples
    std::vector<uint32_t> at;
    for (uint32_t now = 21; now < 60; ++now) {
        const int16_t before = noise.level();
        if (noise.step() != before) at.push_back(now);
    }
    CHECK(at == std::vector<uint32_t>({24, 32, 40, 48, 56}));
}

TEST_MAIN_BEGIN
    RUN(the_first_values_by_hand);
    RUN(the_sequence_has_65535_values);
    RUN(the_clock_of_every_setting);
    RUN(a_new_clock_keeps_the_count);
TEST_MAIN_END
