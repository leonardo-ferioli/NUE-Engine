// Sounds to encode, and how near what comes back is to them.
#pragma once
#include "bit_writer.hpp"
#include "common/gain.hpp"
#include "nue_legacy/atrac/atrac.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace atrac_test {

using Sound = std::vector<double>;

inline Sound sine(size_t samples, double cycles_per_sample, double loudness, double phase = 0) {
    Sound out(samples);
    for (size_t i = 0; i < samples; ++i) out[i] = loudness * std::sin(2 * std::numbers::pi * (cycles_per_sample * static_cast<double>(i) + phase));
    return out;
}
inline Sound noise(size_t samples, double loudness, uint32_t seed) {
    Dice dice(seed);
    Sound out(samples);
    for (double& sample : out) sample = loudness * (static_cast<double>(dice.below(1u << 20)) / (1u << 19) - 1.0);
    return out;
}

// Signal to difference in decibels, when `got` is `wanted`, `late` samples later. The first `skipped` samples do not count.
template <typename Samples>
double nearness(const Sound& wanted, const Samples& got, size_t late, size_t skipped) {
    double signal = 0, difference = 0;
    for (size_t i = skipped; i + late < got.size() && i < wanted.size(); ++i) {
        const double by = static_cast<double>(got[i + late]) - wanted[i];
        signal += wanted[i] * wanted[i];
        difference += by * by;
    }
    if (signal == 0) return -1000;
    return 10 * std::log10(signal / (difference + 1e-30));
}

// The loudness that a gain curve stands for, sample by sample: powers of two, in between a straight line of the exponent over one step.
inline double loudness_at(const nue::legacy::atrac::GainRule& rule, const nue::legacy::atrac::GainCurve& curve, uint32_t sample) {
    const auto exponent = [&](uint32_t point) { return point < curve.points ? static_cast<double>(rule.neutral) - curve.level[point] : 0.0; };
    for (uint32_t point = 0; point < curve.points; ++point) {
        const uint32_t change = curve.place[point] * rule.step;
        if (sample < change) return std::exp2(exponent(point));
        if (sample < change + rule.step) return std::exp2(exponent(point) + (exponent(point + 1) - exponent(point)) * (sample - change) / rule.step);
    }
    return 1;
}
// What an encoder divides the 2 count samples of a transform by, so that `overlap` brings the sound back.
inline double levelling(const nue::legacy::atrac::GainRule& rule, const nue::legacy::atrac::GainCurve& before, const nue::legacy::atrac::GainCurve& now, uint32_t sample,
                        uint32_t count) {
    if (sample >= count) return loudness_at(rule, now, sample - count);
    const double first = now.points != 0 ? std::exp2(static_cast<double>(rule.neutral) - now.level[0]) : 1;
    return loudness_at(rule, before, sample) * first;
}

struct Played { std::vector<std::vector<float>> channel; bool right = true; };
inline Played play(nue::legacy::atrac::Decoder& decoder, uint32_t channels, uint32_t samples, const std::vector<std::vector<uint8_t>>& frames) {
    Played out;
    out.channel.resize(channels);
    std::vector<float> mixed(size_t{samples} * channels);
    for (const auto& frame : frames) {
        out.right &= decoder.decode(frame, mixed);
        for (size_t i = 0; i < mixed.size(); ++i) out.channel[i % channels].push_back(mixed[i]);
    }
    return out;
}

}  // namespace atrac_test
