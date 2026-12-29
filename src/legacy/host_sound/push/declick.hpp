// A sound that stops, begins or goes on elsewhere in the middle of a wave would click. The step is taken out of it and given back over 128 frames (under 3 ms). A sound that
// begins or ends in silence has no step, and nothing is done to it.
#pragma once
#include "layout/fold.hpp"

#include <cstdint>

namespace nue::legacy::host_sound {

class Declick {
public:
    static constexpr uint32_t kFrames = 128;
    explicit Declick(uint32_t channels) : channels_(channels) {}
    void jump(const float* to) {                            // before pass() of the first frame after the break
        for (uint32_t c = 0; c < channels_; ++c) step_[c] = last_[c] - to[c];
        left_ = kFrames;
    }
    void pass(float* frame) {
        const float part = float(left_) / kFrames;
        if (left_) --left_;
        for (uint32_t c = 0; c < channels_; ++c) last_[c] = frame[c] += step_[c] * part;
    }
private:
    const uint32_t channels_;
    float last_[kMostChannels] = {}, step_[kMostChannels] = {};
    uint32_t left_ = 0;
};

}  // namespace nue::legacy::host_sound
