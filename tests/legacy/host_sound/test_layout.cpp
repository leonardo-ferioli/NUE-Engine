// Which speaker hears which channel, and how loud.
#include "layout/fold.hpp"
#include "layout/format.hpp"
#include "nue_test.h"

#include <cstdint>
#include <initializer_list>
#include <limits>

using namespace nue::legacy::host_sound;

namespace {
constexpr float kLess = 0.70710678f;
// One channel alone, at 1: what every speaker gives.
void check(uint32_t from, uint32_t to, uint32_t channel, std::initializer_list<float> expected, float left = 1, float right = 1) {
    const Fold fold(from, to);
    float in[kMostChannels] = {}, out[kMostChannels] = {};
    in[channel] = 1;
    fold.frame(in, out, left, right);
    CHECK_EQ(expected.size(), size_t(to));
    uint32_t t = 0;
    for (const float e : expected) {
        if (!(out[t] > e - 1e-6f && out[t] < e + 1e-6f)) std::printf("  channel %u of %u, speaker %u of %u: %f and not %f\n", channel, from, t, to, double(out[t]), double(e));
        CHECK_NEAR(out[t], e, 1e-6);
        ++t;
    }
}
}  // namespace

TEST_CASE(what_both_have_stays) {
    for (const uint32_t n : {2u, 4u, 6u, 8u}) {
        const Fold fold(n, n);
        const float in[kMostChannels] = {1, -2, 3, -4, 5, -6, 7, -8};
        float out[kMostChannels] = {};
        fold.frame(in, out, 1, 1);
        for (uint32_t c = 0; c < n; ++c) CHECK_EQ(out[c], in[c]);
    }
    for (uint32_t c = 0; c < 2; ++c) check(2, 8, c, {c == 0 ? 1.0f : 0.0f, c == 1 ? 1.0f : 0.0f, 0, 0, 0, 0, 0, 0});
    check(6, 8, 2, {0, 0, 1, 0, 0, 0, 0, 0});
    check(6, 8, 3, {0, 0, 0, 1, 0, 0, 0, 0});
    check(6, 8, 4, {0, 0, 0, 0, 1, 0, 0, 0});
    check(4, 6, 2, {0, 0, 0, 0, 1, 0});
    check(4, 6, 3, {0, 0, 0, 0, 0, 1});
}

TEST_CASE(what_is_not_there_goes_to_its_side) {
    check(1, 2, 0, {1, 1});
    check(1, 6, 0, {1, 1, 0, 0, 0, 0});
    check(4, 2, 2, {kLess, 0});
    check(4, 2, 3, {0, kLess});
    check(8, 6, 6, {0, 0, 0, 0, kLess, 0});
    check(8, 6, 7, {0, 0, 0, 0, 0, kLess});
    check(6, 4, 2, {kLess, kLess, 0, 0});
    check(6, 4, 3, {0, 0, 0, 0});
    // Six and eight channels in two are half as loud.
    check(6, 2, 0, {0.5f, 0});
    check(6, 2, 2, {kLess / 2, kLess / 2});
    check(6, 2, 3, {0, 0});
    check(6, 2, 5, {0, kLess / 2});
    check(8, 2, 6, {kLess / 2, 0});
    check(8, 2, 7, {0, kLess / 2});
    // To one speaker: the middle of all but the low one.
    check(2, 1, 1, {0.5f});
    check(6, 1, 3, {0});
    check(6, 1, 4, {0.2f});
    check(1, 1, 0, {1});
}

TEST_CASE(levels_by_side) {
    check(2, 2, 0, {0.25f, 0}, 0.25f, 0.75f);
    check(2, 2, 1, {0, 0.75f}, 0.25f, 0.75f);
    check(8, 8, 4, {0, 0, 0, 0, 0.25f, 0, 0, 0}, 0.25f, 0.75f);
    check(8, 8, 7, {0, 0, 0, 0, 0, 0, 0, 0.75f}, 0.25f, 0.75f);
    check(8, 8, 2, {0, 0, 0.5f, 0, 0, 0, 0, 0}, 0.25f, 0.75f);               // the centre has half of each
    check(1, 2, 0, {0.25f, 0.75f}, 0.25f, 0.75f);
    check(6, 2, 2, {0.25f * kLess / 2, 0.75f * kLess / 2}, 0.25f, 0.75f);
    check(2, 1, 0, {0.125f}, 0.25f, 0.75f);
}

TEST_CASE(what_is_no_sound) {
    CHECK_EQ(sound(0.5f), 0.5f);
    CHECK_EQ(sound(-3), -3.0f);                             // loud is not wrong
    CHECK_EQ(sound(std::numeric_limits<float>::infinity()), 0.0f);
    CHECK_EQ(sound(std::numeric_limits<float>::quiet_NaN()), 0.0f);
}

TEST_MAIN_BEGIN
RUN(what_both_have_stays);
RUN(what_is_not_there_goes_to_its_side);
RUN(levels_by_side);
RUN(what_is_no_sound);
TEST_MAIN_END
