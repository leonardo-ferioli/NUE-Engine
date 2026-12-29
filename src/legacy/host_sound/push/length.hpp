// How much sound the ring keeps between the console and the device. As long as was asked for, but never less than one push and one request of the device together and two fifths
// more: with less it would run dry between two of them, or while the player still learns how far the clocks are apart. The console's thread measures its pushes, the mix thread
// reads the result.
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>

namespace nue::legacy::host_sound {

class Length {
public:
    // In seconds; `ring` is the size of the ring in frames. A port's mixer does not say how much is asked of it at once: 10 ms, as most devices do.
    Length(double latency, double request, uint32_t ring) : latency_(latency), request_(std::max(request, 0.01)), ring_(ring), wanted_(float(std::max(latency, kRoom * request_))) {}
    void pushed(double seconds) {
        longest_ = std::max(seconds, longest_ - seconds * kForget);
        wanted_.store(float(std::max(latency_, kRoom * (longest_ + request_))), std::memory_order_relaxed);
    }
    // At that rate. Half the ring at most, because a ring that is full has twice as much.
    uint32_t frames(float rate) const { return std::clamp(uint32_t(wanted_.load(std::memory_order_relaxed) * rate), 1u, ring_ / 2); }
private:
    static constexpr double kRoom = 1.4;                    // the ring of a console that is 0.49 % too slow gets shorter by a third before the speed has caught up
    static constexpr double kForget = 0.003;                // a console that goes back to short pushes gets its short delay back: 4 ms for each second, which the player can follow
    const double latency_, request_;
    const uint32_t ring_;
    double longest_ = 0;                                    // the console's thread
    std::atomic<float> wanted_;
};

}  // namespace nue::legacy::host_sound
