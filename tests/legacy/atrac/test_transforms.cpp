// The stages between lines and sound, each on its own: the cosine transform against its definition, and every filter bank with gain control against an analysis that is written
// from the definitions. What goes in has to come out, only later.
#include "nue_test.h"
#include "atrac3/band_joiner.hpp"
#include "atrac3/frame.hpp"
#include "atrac3plus/filter_bank.hpp"
#include "common/transform.hpp"
#include "plus_encoder.hpp"
#include "three_encoder.hpp"

using namespace nue::legacy::atrac;
using namespace atrac_test;

namespace {
TEST_CASE(cosine_transform) {
    for (uint32_t size = 4; size <= 256; size *= 2) {
        const CosineTransform transform(size);
        const Sound in = noise(size, 1, size);
        std::vector<float> lines(in.begin(), in.end()), fast(size), wide(2 * size);
        transform.dct4(lines.data(), fast.data());
        transform.inverse_mdct(lines.data(), wide.data());
        double worst = 0;
        for (uint32_t k = 0; k < size; ++k) {
            double sum = 0;
            for (uint32_t n = 0; n < size; ++n) sum += in[n] * std::cos(std::numbers::pi / size * (n + 0.5) * (k + 0.5));
            worst = std::max(worst, std::abs(sum - static_cast<double>(fast[k])));
        }
        for (uint32_t n = 0; n < 2 * size; ++n) {
            double sum = 0;
            for (uint32_t k = 0; k < size; ++k) sum += in[k] * std::cos(std::numbers::pi / (4 * size) * (2 * n + 1 + size) * (2 * k + 1));
            worst = std::max(worst, std::abs(sum - static_cast<double>(wide[n])));
        }
        CHECK_NEAR(worst, 0, 1e-4);
    }
    CHECK(&CosineTransform::of(128) == &CosineTransform::of(128));
}

GainCurve deal_curve(Dice& dice) {
    GainCurve out;
    out.points = dice.below(8);
    uint32_t taken = 0;
    for (uint32_t i = 0; i < out.points; ++i) {
        out.level[i] = static_cast<uint8_t>(dice.from(1, 9));
        out.place[i] = static_cast<uint8_t>(taken + dice.below(4));
        taken = out.place[i] + 1u;
    }
    return out;
}

TEST_CASE(gain_ramps) {
    // Silence before, one curve, and a constant: what comes out is the curve itself.
    GainCurve curve;
    curve.points = 2;
    curve.level = {3, 7};
    curve.place = {2, 5};
    for (const GainRule& rule : {kGainAtrac3, kGainAtrac3plus}) {
        std::vector<float> windowed(512, 0.0f), tail(256, 1.0f), out(256);
        overlap(rule, curve, {}, windowed.data(), tail.data(), out.data(), 256);
        double worst = 0;
        for (uint32_t i = 0; i < 256; ++i) worst = std::max(worst, std::abs(static_cast<double>(out[i]) / loudness_at(rule, curve, i) - 1));
        CHECK_NEAR(worst, 0, 1e-5);
        CHECK_NEAR(out[0], std::exp2(static_cast<double>(rule.neutral) - 3), 1e-6);
        CHECK_NEAR(out[4 * rule.step], std::exp2(static_cast<double>(rule.neutral) - 7), 1e-6);
        CHECK_NEAR(out[255], 1, 1e-6);
        // The first level of the new frame lifts the new frame only.
        std::fill(windowed.begin(), windowed.end(), 1.0f);
        std::fill(tail.begin(), tail.end(), 0.25f);
        overlap(rule, {}, curve, windowed.data(), tail.data(), out.data(), 256);
        CHECK_NEAR(out[100], std::exp2(static_cast<double>(rule.neutral) - 3) + 0.25, 1e-5);
        CHECK_NEAR(tail[100], 1, 0);
    }
}

TEST_CASE(bands_of_atrac3plus_come_back) {
    Dice dice(11);
    constexpr size_t kFrames = 40;
    for (uint32_t band = 0; band < 2; ++band) {
        for (uint32_t with_gain = 0; with_gain < 2; ++with_gain) {
            const Sound sound = noise(128 * kFrames, 1000, 12 + band);
            std::vector<float> tail(128, 0.0f), out;
            GainCurve before;
            bool steep_before = false;
            for (size_t frame = 0; frame < kFrames; ++frame) {
                const GainCurve now = with_gain != 0 ? deal_curve(dice) : GainCurve{};
                const bool steep = dice.below(2) != 0;                          // all four pairs of windows
                const auto exact = band_lines(sound, frame, band != 0, steep_before, steep, before, now);
                std::vector<float> lines(exact.begin(), exact.end()), windowed(256), samples(128);
                plus::band_to_time(lines.data(), band != 0, steep_before, steep, windowed.data());
                overlap(kGainAtrac3plus, before, now, windowed.data(), tail.data(), samples.data(), 128);
                out.insert(out.end(), samples.begin(), samples.end());
                before = now;
                steep_before = steep;
            }
            const double back = nearness(sound, out, 128, 0);
            std::printf("  transform of ATRAC3plus, %s gain control: %.1f dB\n", with_gain != 0 ? "with" : "without", back);
            CHECK(back > (with_gain != 0 ? 70.0 : 110.0));
        }
    }
}

TEST_CASE(bands_of_atrac3_come_back) {
    Dice dice(13);
    constexpr size_t kFrames = 30;
    for (uint32_t band = 0; band < 2; ++band) {
        for (uint32_t with_gain = 0; with_gain < 2; ++with_gain) {
            const Sound sound = noise(256 * kFrames, 1, 14 + band);
            std::vector<float> tail(256, 0.0f), out;
            GainCurve before;
            for (size_t frame = 0; frame < kFrames; ++frame) {
                const GainCurve now = with_gain != 0 ? deal_curve(dice) : GainCurve{};
                const auto exact = three_band_lines(sound, frame, band != 0, before, now);
                std::vector<float> lines(exact.begin(), exact.end()), windowed(512), samples(256);
                three::band_to_time(lines.data(), band != 0, windowed.data());
                overlap(kGainAtrac3, before, now, windowed.data(), tail.data(), samples.data(), 256);
                out.insert(out.end(), samples.begin(), samples.end());
                before = now;
            }
            const double back = nearness(sound, out, 256, 0);
            std::printf("  transform of ATRAC3, %s gain control: %.1f dB\n", with_gain != 0 ? "with" : "without", back);
            CHECK(back > (with_gain != 0 ? 70.0 : 110.0));
        }
    }
}

TEST_CASE(sixteen_bands_join) {
    const Sound sound = noise(2048 * 5, 0.5, 15);
    const PlusBands bands = split_bands(sound);
    plus::BandJoiner joiner;
    std::vector<float> out;
    const auto run = [&](size_t frame) {
        std::vector<float> in(2048), samples(2048);
        for (uint32_t band = 0; band < 16; ++band)
            for (uint32_t i = 0; i < 128; ++i) in[band * 128 + i] = static_cast<float>(bands[band][frame * 128 + i]);
        joiner.run(in.data(), samples.data());
        return samples;
    };
    for (size_t frame = 0; frame < 5; ++frame) {
        const auto samples = run(frame);
        out.insert(out.end(), samples.begin(), samples.end());
    }
    const double back = nearness(sound, out, 383, 0);
    std::printf("  16 bands: %.1f dB\n", back);
    CHECK(back > 110);
    // After a reset nothing of what was is left.
    joiner.reset();
    const auto again = run(0);
    CHECK(std::equal(again.begin(), again.end(), out.begin()));
}

TEST_CASE(four_bands_join) {
    const Sound sound = noise(1024 * 6, 0.5, 16);
    const ThreeBands bands = split_in_four(sound);
    three::BandJoiner joiner;
    std::vector<float> out;
    for (size_t frame = 0; frame < 6; ++frame) {
        std::vector<float> in(1024), samples(1024);
        for (uint32_t band = 0; band < 4; ++band)
            for (uint32_t i = 0; i < 256; ++i) in[band * 256 + i] = static_cast<float>(bands[band][frame * 256 + i]);
        joiner.run(in.data(), samples.data());
        out.insert(out.end(), samples.begin(), samples.end());
    }
    const double back = nearness(sound, out, 3 * 46, 0);
    std::printf("  4 bands: %.1f dB\n", back);
    CHECK(back > 65);                                   // the format's filters themselves come back only this far
}
}  // namespace

TEST_MAIN_BEGIN
RUN(cosine_transform);
RUN(gain_ramps);
RUN(bands_of_atrac3plus_come_back);
RUN(bands_of_atrac3_come_back);
RUN(sixteen_bands_join);
RUN(four_bands_join);
TEST_MAIN_END
