#include "push/source.hpp"

#include <algorithm>

namespace nue::legacy::host_sound {

// A sound that is shorter than the ring, and after which nothing comes, plays when it has waited as long as the ring would have made it wait.
bool Source::filled(float rate) {
    const uint32_t wanted = length_.frames(rate);
    const uint64_t end = ring_.written();
    if (end != end_) { end_ = end; still_ = 0; }
    const uint32_t waiting = ring_.waiting();
    return waiting && (waiting >= wanted || ++still_ >= wanted);
}

float Source::next(float* frame, float rate) {
    if (!plays_ && filled(rate)) { plays_ = jumped_ = true; still_ = 0; }
    if (plays_) {
        if (const Ring::Read r = ring_.read(frame); r.any) {
            if (r.jumped && !quiet_) jumped_ = true;
            if (r.jumped || quiet_) declick_.jump(frame);
            quiet_ = false;
            heard_ = true;
            declick_.pass(frame);
            return r.rate;
        }
        plays_ = false;
    }
    std::fill_n(frame, channels_, 0.0f);
    if (!quiet_) declick_.jump(frame);
    quiet_ = true;
    silent_ += heard_;
    declick_.pass(frame);
    return rate;
}

}  // namespace nue::legacy::host_sound
