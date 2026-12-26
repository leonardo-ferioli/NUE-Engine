#include "acp/resampler.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace nue::legacy::xone::audio::acp {
namespace {
// A windowed sine of 32 points at 64 places between two samples. The faster the sound goes, the lower the cut: seven sets, up to 4 times.
constexpr uint32_t kPoints = 32, kPlaces = 64, kSets = 7;
struct Tables {
    alignas(64) float at[kSets][kPlaces + 1][kPoints];
    Tables() {
        constexpr double kPi = 3.14159265358979323846, kBeta = 7.0;
        const auto bessel = [](double x) { double sum = 1, term = 1; for (int k = 1; k < 30; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; } return sum; };
        for (uint32_t set = 0; set < kSets; ++set) {
            const double cut = 0.92 / std::pow(2.0, set / 3.0);
            for (uint32_t place = 0; place <= kPlaces; ++place) {
                double sum = 0, w[kPoints];
                for (uint32_t p = 0; p < kPoints; ++p) {
                    const double x = double(p) - 15 - double(place) / kPlaces, edge = x / 16;
                    w[p] = std::abs(edge) >= 1 ? 0 : (x == 0 ? cut : std::sin(kPi * cut * x) / (kPi * x)) * bessel(kBeta * std::sqrt(1 - edge * edge)) / bessel(kBeta);
                    sum += w[p];
                }
                for (uint32_t p = 0; p < kPoints; ++p) at[set][place][p] = float(w[p] / sum);
            }
        }
    }
};
const Tables& tables() { static const Tables* t = new Tables; return *t; }

uint32_t set_for(uint32_t ratio) {
    static constexpr uint32_t kEdges[kSets - 1] = {264000, 330300, 416200, 524400, 660600, 832300};         // 2^(n/3), a little above
    return uint32_t(std::upper_bound(std::begin(kEdges), std::end(kEdges), ratio) - std::begin(kEdges));
}
inline float dot(const float* a, const float* b) {
    float lane[8] = {};
    for (uint32_t p = 0; p < kPoints; p += 8) for (uint32_t k = 0; k < 8; ++k) lane[k] += a[p + k] * b[p + k];
    return (lane[0] + lane[4]) + (lane[1] + lane[5]) + ((lane[2] + lane[6]) + (lane[3] + lane[7]));
}
}  // namespace

void Resampler::reset(uint32_t channels) {
    channels_ = std::min(channels, 2u);
    count_ = kBefore;                                       // silence before the sound
    position_ = uint64_t(kBefore) << 18;
    for (auto& s : sound_) std::fill(std::begin(s), std::end(s), 0.0f);
}

bool Resampler::run(uint32_t ratio, Next next, void* user, float* const* out) {
    if (!channels_) return false;
    const uint32_t last = uint32_t((position_ + uint64_t(ratio) * (kSamples - 1)) >> 18), wanted = last + 1 + kAfter;
    bool whole = true;
    while (count_ < wanted) {
        float* const to[2] = {sound_[0] + count_, sound_[1] + count_};
        if (!next(user, to)) {
            whole = count_ > last;                          // the few samples after the last one are only for the filter
            for (uint32_t k = 0; k < channels_; ++k) std::fill(sound_[k] + count_, sound_[k] + wanted, 0.0f);
            count_ = wanted;
            break;
        }
        count_ += kSamples;
    }
    if (ratio == kSrcOne && !(position_ & (kSrcOne - 1))) for (uint32_t k = 0; k < channels_; ++k) std::memcpy(out[k], sound_[k] + (position_ >> 18), kSamples * sizeof(float));
    else {
        const auto& set = tables().at[set_for(ratio)];
        uint64_t at = position_;
        for (uint32_t s = 0; s < kSamples; ++s, at += ratio) {
            const uint32_t fraction = uint32_t(at) & (kSrcOne - 1), place = fraction >> 12;
            const float t = float(fraction & 4095) * (1.0f / 4096.0f);
            const float *a = set[place], *b = set[place + 1];
            alignas(32) float w[kPoints];
            for (uint32_t p = 0; p < kPoints; ++p) w[p] = a[p] + (b[p] - a[p]) * t;
            for (uint32_t k = 0; k < channels_; ++k) out[k][s] = dot(sound_[k] + (at >> 18) - kBefore, w);
        }
    }
    position_ += uint64_t(ratio) * kSamples;
    const uint32_t gone = std::min(uint32_t(position_ >> 18) - kBefore, count_);
    if (gone) {
        for (uint32_t k = 0; k < channels_; ++k) std::memmove(sound_[k], sound_[k] + gone, (count_ - gone) * sizeof(float));
        count_ -= gone;
        position_ -= uint64_t(gone) << 18;
    }
    return whole;
}

}  // namespace nue::legacy::xone::audio::acp
