// The curve between the samples: what goes in comes out, what the lower rate cannot hold does not, and a new rate begins at the very frame that has it.
#include "nue_test.h"
#include "resample/resampler.hpp"
#include "tone.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace nue::legacy::host_sound;

TEST_CASE(same_rate_changes_nothing) {
    Resampler r(2, 48000, 48000);
    uint32_t made = 0;
    for (uint32_t i = 1; i <= 3000; ++i) {
        float out[2];
        r.frame(1, out, [&](float* frame) { ++made; frame[0] = float(made) * 0.37f; frame[1] = -float(made); return 48000.0f; });
        CHECK_EQ(made, i);
        const float heard = i > Resampler::kDelay ? float(i - Resampler::kDelay) : 0;
        CHECK(out[0] == heard * 0.37f && out[1] == -heard);
    }
}

TEST_CASE(tones) {
    struct Case { uint32_t from, to; double hertz, level; };
    for (const Case c : {Case{48000, 48000, 1000, 1}, Case{32000, 48000, 1000, 1}, Case{32000, 48000, 14000, 1}, Case{8000, 48000, 3000, 1}, Case{48000, 192000, 20000, 1}, Case{48000, 44100, 20000, 0.98},
                         Case{48000, 32000, 10000, 1}, Case{96000, 48000, 18000, 1}, Case{96000, 44100, 18000, 1}, Case{192000, 48000, 5000, 1}}) {
        for (const float speed : {1.0f, 1.003f, 0.996f}) {
            Resampler r(1, c.from, c.to);
            uint32_t made = 0;
            std::vector<float> heard;
            for (int i = 0; i < 5000; ++i) {
                float out = 0;
                r.frame(speed, &out, [&](float* frame) { *frame = float(std::sin(kTurn * c.hertz * made++ / c.from)); return float(c.from); });
                heard.push_back(out);
            }
            const Tone t = fit(std::span<const float>(heard).subspan(600), c.hertz * double(speed) / c.to);
            CHECK_NEAR(t.level, c.level, 0.006);
            CHECK(t.rest < -64);
            CHECK_NEAR(made, 5000.0 * double(speed) * c.from / c.to, 1.5);
        }
    }
}

// A rate that cannot hold a tone must not turn it into another one.
TEST_CASE(what_does_not_fit_stays_out) {
    struct Case { uint32_t from, to; double hertz; };
    for (const Case c : {Case{96000, 48000, 30000}, Case{48000, 32000, 22000}, Case{96000, 32000, 23000}}) {
        Resampler r(1, c.from, c.to);
        uint32_t made = 0;
        float most = 0;
        for (int i = 0; i < 5000; ++i) {
            float out = 0;
            r.frame(1, &out, [&](float* frame) { *frame = float(std::sin(kTurn * c.hertz * made++ / c.from)); return float(c.from); });
            if (i > 600) most = std::max(most, std::fabs(out));
        }
        CHECK(most < 0.001f);
    }
}

TEST_CASE(ramp) {
    struct Case { uint32_t from, to; float speed; };
    for (const Case c : {Case{48000, 48000, 1.003f}, Case{48000, 48000, 0.995f}, Case{32000, 48000, 1}, Case{48000, 44100, 0.997f}, Case{96000, 48000, 1.001f}}) {
        Resampler r(1, c.from, c.to);
        uint32_t made = 0;
        double first = 0, worst = 0;
        const double each = double(c.speed) * c.from / c.to;
        for (int i = 0; i < 3000; ++i) {
            float out = 0;
            r.frame(c.speed, &out, [&](float* frame) { *frame = float(++made); return float(c.from); });
            if (i == 600) first = out;
            if (i >= 600) worst = std::fmax(worst, std::fabs(out - (first + each * (i - 600))));
        }
        CHECK(worst < 0.01);                                // of the step from one sample to the next
        CHECK_NEAR(first, 601 * each - Resampler::kDelay, 1.01);
    }
}

TEST_CASE(a_level_stays) {
    Resampler r(8, 44100, 48000);
    float out[8] = {};
    for (int i = 0; i < 2000; ++i) {
        r.frame(1.0f + 0.004f * float(std::sin(i * 0.01)), out, [&](float* frame) { for (int c = 0; c < 8; ++c) frame[c] = float(c); return 44100.0f; });
        if (i > 100) for (int c = 0; c < 8; ++c) CHECK_NEAR(out[c], c, 5e-5);
    }
}

// The console writes a sound that goes on through the change: what is heard is the same tone, at the same place in it, as if nothing had changed.
TEST_CASE(another_rate) {
    struct Case { uint32_t before, after; double off; };
    for (const Case c : {Case{32000, 48000, 0.003}, Case{48000, 32000, 0.003}, Case{48000, 44100, 0.003}, Case{32000, 32028, 0.001}}) {
        Resampler r(1, c.before, 48000);
        double time = 0, worst = 0;
        uint32_t made = 0;
        const uint32_t begins = uint32_t(uint64_t(3000) * 48000 / c.before);
        // The place in the tone, from what was heard before the change.
        const double late = double(Resampler::kDelay) / c.before;
        for (uint32_t i = 0; i < begins + 3000; ++i) {
            float out = 0;
            r.frame(1, &out, [&](float* frame) {
                const uint32_t rate = made++ < 3000 ? c.before : c.after;
                *frame = float(std::sin(kTurn * 500 * time));
                time += 1.0 / rate;
                return float(rate);
            });
            const double at = double(i + 1) / 48000 - 1.0 / c.before - late;                         // the first frame of the source is at nothing, and comes after one step
            if (i > 600) worst = std::fmax(worst, std::fabs(out - std::sin(kTurn * 500 * at)));
        }
        CHECK(worst < c.off);
    }
}

TEST_MAIN_BEGIN
RUN(same_rate_changes_nothing);
RUN(tones);
RUN(what_does_not_fit_stays_out);
RUN(ramp);
RUN(a_level_stays);
RUN(another_rate);
TEST_MAIN_END
