// The level of one side. A new one is reached in steps of 1/256 for each frame of the mixer: from silence to full in about 5 ms.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>

namespace nue::legacy::host_sound {

class Level {
public:
    void set(float level) { if (std::isfinite(level)) wanted_.store(std::clamp(level, 0.0f, 16.0f), std::memory_order_relaxed); }       // any thread
    float next() {                                                                                   // the mix thread
        const float to = wanted_.load(std::memory_order_relaxed);
        now_ = std::fabs(to - now_) <= kStep ? to : now_ + std::copysign(kStep, to - now_);
        return now_;
    }
private:
    static constexpr float kStep = 1.0f / 256;
    std::atomic<float> wanted_{1};
    float now_ = 1;
};

}  // namespace nue::legacy::host_sound
