// Whole blocks from the console, single frames to the mixer: what is left of a block waits for the next request.
#pragma once
#include "layout/format.hpp"
#include "nue_legacy/host_sound/output.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace nue::legacy::host_sound {

class Blocks {
public:
    Blocks(uint32_t channels, uint32_t frames, Pull::Fill fill) : channels_(channels), block_(size_t(channels) * frames), next_(block_.size()), fill_(std::move(fill)) {}
    bool empty() const { return next_ == block_.size(); }
    const float* next() {
        if (empty()) {
            std::fill(block_.begin(), block_.end(), 0.0f);  // what the console leaves out is silent, and not the block before
            fill_(block_);
            next_ = 0;
            for (float& sample : block_) sample = sound(sample);
        }
        const float* frame = &block_[next_];
        next_ += channels_;
        return frame;
    }
private:
    const uint32_t channels_;
    std::vector<float> block_;
    size_t next_;
    const Pull::Fill fill_;
};

}  // namespace nue::legacy::host_sound
