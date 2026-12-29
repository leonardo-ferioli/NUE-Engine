// The mix thread's end of the ring: one frame after the other, and silence while there is none. It begins when the ring has its wanted length, and begins anew after it ran dry.
#pragma once
#include "push/declick.hpp"
#include "push/length.hpp"
#include "push/ring.hpp"

#include <cstdint>

namespace nue::legacy::host_sound {

class Source {
public:
    Source(uint32_t channels, Ring& ring, const Length& length) : channels_(channels), ring_(ring), length_(length), declick_(channels) {}
    // The next frame and the rate it was made at; `rate` is that of the console now, for the frames of silence.
    float next(float* frame, float rate);
    bool plays() const { return plays_; }
    bool jumped() { const bool j = jumped_; jumped_ = false; return j; }      // since the last call the ring was filled, or cut because it was full
    uint64_t silent() const { return silent_; }             // frames that were missing since the first sound
private:
    bool filled(float rate);
    const uint32_t channels_;
    Ring& ring_;
    const Length& length_;
    Declick declick_;
    bool plays_ = false, jumped_ = false, quiet_ = true, heard_ = false;
    uint64_t end_ = 0, silent_ = 0;
    uint32_t still_ = 0;                                    // frames of silence since the console gave something
};

}  // namespace nue::legacy::host_sound
