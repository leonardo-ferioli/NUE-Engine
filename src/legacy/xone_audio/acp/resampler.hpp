// A sound of one or two channels read at any speed, 128 samples at a time: what an SRC context remembers between two runs.
#pragma once
#include "acp/contexts.hpp"

namespace nue::legacy::xone::audio::acp {

class Resampler {
public:
    void reset(uint32_t channels);
    uint32_t channels() const { return channels_; }
    // More sound is asked for with next(user, out): 128 samples per channel, false when there is none; silence takes its place.
    using Next = bool (*)(void* user, float* const* out);
    bool run(uint32_t ratio, Next next, void* user, float* const* out);        // ratio with 18 bits after the point. false: it had to use silence
private:
    static constexpr uint32_t kBefore = 15, kAfter = 16, kRoom = 1024;
    uint32_t channels_ = 0, count_ = 0;
    uint64_t position_ = 0;                                 // in sound_, 18 bits after the point
    float sound_[2][kRoom];
};

}  // namespace nue::legacy::xone::audio::acp
