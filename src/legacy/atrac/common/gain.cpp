#include "gain.hpp"
#include <algorithm>
#include <cmath>

namespace nue::legacy::atrac {
namespace {
float loudness(const GainRule& rule, uint32_t level) { return std::ldexp(1.0f, static_cast<int>(rule.neutral) - static_cast<int>(level)); }
}  // namespace

void overlap(const GainRule& rule, const GainCurve& before, const GainCurve& now, const float* windowed, float* tail, float* out, uint32_t count) {
    // The second half of the frame before was levelled by its own curve, the first half of this one by the first level of this frame's.
    const float scale = now.points != 0 ? loudness(rule, now.level[0]) : 1.0f;
    for (uint32_t i = 0; i < count; ++i) out[i] = windowed[i] * scale + tail[i];

    uint32_t at = 0;
    for (uint32_t point = 0; point < before.points; ++point) {
        const uint32_t level = before.level[point], next = point + 1 < before.points ? before.level[point + 1] : rule.neutral;
        const uint32_t change = before.place[point] * rule.step;
        float gain = loudness(rule, level);
        for (; at < std::min(change, count); ++at) out[at] *= gain;
        const float slope = std::exp2(-(static_cast<float>(next) - static_cast<float>(level)) / static_cast<float>(rule.step));
        for (; at < std::min(change + rule.step, count); ++at) {
            out[at] *= gain;
            gain *= slope;
        }
    }
    std::copy_n(windowed + count, count, tail);
}

}  // namespace nue::legacy::atrac
