// Frames at the rate they were made at to frames at the mixer's rate. Every frame brings its rate, and it counts from the moment that frame is heard, so the speed may change in
// the middle of a sound without a break. Where the source is the faster one the curve is stretched, which keeps out what the mixer's rate cannot hold.
#pragma once
#include "layout/fold.hpp"
#include "resample/kernel.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace nue::legacy::host_sound {

class Resampler {
public:
    // The curve is stretched two and a half times at most, enough for 96 kHz at 44.1. Every sound is late by as much, whatever its rate: a delay that changed would be heard.
    static constexpr float kMostStretch = 2.5f;
    static constexpr uint32_t kDelay = uint32_t(Kernel::kReach * kMostStretch), kFrames = 2 * kDelay + 1;

    Resampler(uint32_t channels, uint32_t rate_in, uint32_t rate_out);
    // The next frame of the mixer. `speed`: how much faster than the rates say. float next(float* frame) gives a frame of the source and returns its rate.
    template <class Next> void frame(float speed, float* out, Next&& next) {
        // One frame of the mixer onwards, through as many of the source as that takes. In time and not in frames: the step may begin at one rate and end at another.
        for (double left = speed;;) {
            const double each = rates_[head_ + kDelay] / rate_out_, rest = (1 - position_) / each;
            step_ = each * speed;
            if (left < rest) { position_ += left * each; break; }
            left -= rest;
            position_ = 0;
            float* place = &frames_[size_t(head_) * channels_];
            const float rate = next(place);
            std::copy_n(place, channels_, place + size_t(kFrames) * channels_);
            rates_[head_] = rates_[head_ + kFrames] = rate;
            head_ = head_ + 1 == kFrames ? 0 : head_ + 1;
        }
        mix(out);
    }
private:
    void mix(float* out);
    const Kernel& kernel_ = Kernel::get();
    const uint32_t channels_;
    const double rate_out_;
    std::vector<float> frames_, rates_;                     // the last kFrames, twice in a row, so that they always lie together: the oldest at head_
    uint32_t head_ = 0;
    double position_ = 0, step_ = 1;                        // between frames kDelay and kDelay + 1 from the oldest
    float stretch_ = 1;
};

}  // namespace nue::legacy::host_sound
