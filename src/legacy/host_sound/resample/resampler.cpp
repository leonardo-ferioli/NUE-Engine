#include "resample/resampler.hpp"

#include <cmath>

namespace nue::legacy::host_sound {

Resampler::Resampler(uint32_t channels, uint32_t rate_in, uint32_t rate_out)
    : channels_(channels), rate_out_(rate_out), frames_(size_t(2 * kFrames) * channels), rates_(2 * kFrames, float(rate_in)),
      stretch_(std::clamp(float(rate_in) / float(rate_out), 1.0f, kMostStretch)) {}

void Resampler::mix(float* out) {
    stretch_ += (std::clamp(float(step_), 1.0f, kMostStretch) - stretch_) / 64;              // another rate, another curve: no step between them either
    const float centre = float(kDelay) + float(position_), reach = float(Kernel::kReach) * stretch_, shrink = 1 / stretch_;
    const int first = std::max(int(std::ceil(centre - reach)), 0), last = std::min(int(std::floor(centre + reach)), int(kFrames) - 1);
    const float* frame = &frames_[size_t(head_ + uint32_t(first)) * channels_];
    float sum = 0, heard[kMostChannels] = {};
    for (int i = first; i <= last; ++i, frame += channels_) {
        const float weight = kernel_.at(std::fabs(float(i) - centre) * shrink);
        sum += weight;
        for (uint32_t c = 0; c < channels_; ++c) heard[c] += weight * frame[c];
    }
    for (uint32_t c = 0; c < channels_; ++c) out[c] = heard[c] / sum;                        // a level stays a level wherever between two frames it is read
}

}  // namespace nue::legacy::host_sound
