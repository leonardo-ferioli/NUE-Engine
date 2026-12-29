// The filter between samples: what is known of its 512 numbers besides the numbers, and the order of the cuts.
#include <cstdint>

#include "nue_legacy/spu/voice.hpp"
#include "nue_test.h"

using namespace nue::legacy::spu;

namespace {

// What sample `which` (0: the oldest) counts at a fraction: one of the numbers of the table. -32768 comes out as the number with the other sign, exactly.
int weight(int which, unsigned fraction) {
    int16_t samples[4] = {0, 0, 0, 0};
    samples[which] = -32768;
    return -interpolate(samples, fraction);
}

}  // namespace

// The newest sample walks up the first half of the bell and the one before it up the second; the older two walk the same way down.
TEST_CASE(the_table_is_one_bell) {
    int before = -1;
    for (unsigned i = 0; i < 512; ++i) {
        const unsigned fraction = i & 255;
        const int newer = weight(i < 256 ? 3 : 2, fraction), older = weight(i < 256 ? 0 : 1, 255 - fraction);
        CHECK_EQ(newer, older);
        CHECK(newer >= before);
        before = newer;
    }
    CHECK_EQ(before, 0x59B3);
    for (unsigned i = 0; i < 16; ++i) CHECK_EQ(weight(3, i), -1);
    CHECK_EQ(weight(3, 16), 0);
}

// The four add up to 255/256, to one unit of rounding.
TEST_CASE(four_weights_add_up) {
    for (unsigned fraction = 0; fraction < 256; ++fraction) {
        const int sum = weight(0, fraction) + weight(1, fraction) + weight(2, fraction) + weight(3, fraction);
        CHECK(sum >= 0x7F7F && sum <= 0x7F81);
    }
}

// A number with a wrong digit would stand out. The third differences of a bell this wide are below one unit, and the rounding of the four numbers in one (once, three times, three times, once) adds up to four.
TEST_CASE(the_table_is_smooth) {
    int table[512];
    for (unsigned i = 0; i < 512; ++i) table[i] = weight(i < 256 ? 3 : 2, i & 255);
    for (unsigned i = 0; i + 3 < 512; ++i) {
        const int third = table[i + 3] - 3 * table[i + 2] + 3 * table[i + 1] - table[i];
        CHECK(third >= -5 && third <= 5);
    }
}

// Each of the four products is cut to one bit more than the result, then the sum is halved, always downwards.
TEST_CASE(products_are_cut_one_by_one) {
    // At fraction 0 the weights are 0x12C7, 0x59B3, 0x1307 and -1: the cuts of 1, 1, 1, 1 are 0, 1, 0, -1, and half of that 0. Of -1, -1, -1, -1: -1, -2, -1, 0: -2.
    CHECK_EQ(weight(0, 0), 0x12C7);
    CHECK_EQ(weight(1, 0), 0x59B3);
    CHECK_EQ(weight(2, 0), 0x1307);
    const int16_t ones[4] = {1, 1, 1, 1}, minus_ones[4] = {-1, -1, -1, -1};
    CHECK_EQ(interpolate(ones, 0), 0);
    CHECK_EQ(interpolate(minus_ones, 0), -2);
    // A steady sound at the top stays below it.
    const int16_t top[4] = {32767, 32767, 32767, 32767};
    CHECK_EQ(interpolate(top, 0), (((0x12C7 * 32767) >> 14) + ((0x59B3 * 32767) >> 14) + ((0x1307 * 32767) >> 14) + ((-1 * 32767) >> 14)) >> 1);
}

TEST_MAIN_BEGIN
    RUN(the_table_is_one_bell);
    RUN(four_weights_add_up);
    RUN(the_table_is_smooth);
    RUN(products_are_cut_one_by_one);
TEST_MAIN_END
