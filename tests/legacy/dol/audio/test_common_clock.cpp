// The audio clock in ticks of the time base: exact, so that it does not drift.
#include "common/audio_clock.hpp"
#include "nue_test.h"

#include <initializer_list>

using namespace nue::legacy::dol::audio;

TEST_CASE(a_frame_lasts) {
    const struct { uint64_t clock; uint32_t rate; uint64_t ticks, frames; } expected[] = {
        {40500000, 48000, 843, 1}, {40500000, 32000, 2529, 2}, {60750000, 48000, 10125, 8}, {60750000, 32000, 30375, 16}};
    for (const auto& e : expected) {
        const FramePeriod p = frame_period(e.clock, e.rate);
        CHECK_EQ(p.ticks, e.ticks);
        CHECK_EQ(p.frames, e.frames);
    }
}

TEST_CASE(there_and_back) {
    for (const uint64_t clock : {40500000ull, 60750000ull})
        for (const uint32_t rate : {32000u, 48000u}) {
            const FramePeriod p = frame_period(clock, rate);
            int wrong = 0;
            for (uint64_t f = 1; f < 5000; ++f) wrong += frames_in(p, ticks_of(p, f)) != f || frames_in(p, ticks_of(p, f) - 1) != f - 1;
            CHECK_EQ(wrong, 0);
            const uint64_t day = 86400ull * 48043;
            CHECK_EQ(frames_in(p, ticks_of(p, day)), day);
        }
}

TEST_CASE(a_second) {
    CHECK_EQ(frames_in(frame_period(40500000, 48000), 40500000), 48042u);      // 48042.7
    CHECK_EQ(frames_in(frame_period(40500000, 32000), 40500000), 32028u);      // 32028.5
    CHECK_EQ(frames_in(frame_period(60750000, 48000), 60750000), 48000u);
    CHECK_EQ(frames_in(frame_period(60750000, 32000), 60750000), 32000u);
}

TEST_MAIN_BEGIN
RUN(a_frame_lasts);
RUN(there_and_back);
RUN(a_second);
TEST_MAIN_END
