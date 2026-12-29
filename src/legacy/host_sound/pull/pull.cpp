// The device leads: every request of the mixer takes frames from the console's blocks, and asks the console for another one when they are used up.
#include "nue_legacy/host_sound/output.hpp"

#include "layout/fold.hpp"
#include "layout/format.hpp"
#include "nue/core.h"
#include "pull/blocks.hpp"
#include "resample/resampler.hpp"
#include "stage/voice.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace nue::legacy::host_sound {
namespace {
constexpr uint32_t kMostFrames = 65536;

class BlockPull final : public Pull {
public:
    BlockPull(std::shared_ptr<Stage> stage, const Format& format, uint32_t block_frames, Fill fill)
        : stage_(std::move(stage)), format_(format), blocks_(format.channels, block_frames, std::move(fill)), resampler_(format.channels, format.rate, stage_->rate),
          fold_(format.channels, stage_->channels) {}
    bool open() { return voice_.open(stage_, [](void* self, float* out, uint32_t frames) { static_cast<BlockPull*>(self)->render(out, frames); }, this, "console, blocks"); }

    void start() override { playing_.store(true, std::memory_order_release); }
    void stop() override {
        playing_.store(false, std::memory_order_release);
        if (!rendering) voice_.settle();
    }
    uint32_t latency_frames() const override {
        const double seconds = stage_->delay();
        return uint32_t(std::ceil(seconds * format_.rate)) + (same_rate() ? 0 : Resampler::kDelay);
    }

private:
    bool same_rate() const { return format_.rate == stage_->rate; }
    void render(float* out, uint32_t frames) {
        if (!playing_.load(std::memory_order_acquire)) { std::fill_n(out, size_t(frames) * stage_->channels, 0.0f); return; }
        rendering = this;
        float frame[kMostChannels];
        for (uint32_t i = 0; i < frames; ++i, out += stage_->channels) {
            if (same_rate()) take(frame);
            else resampler_.frame(1, frame, [this](float* next) { take(next); return float(format_.rate); });
            fold_.frame(frame, out, 1, 1);
        }
        rendering = nullptr;
    }
    void take(float* frame) {
        if (blocks_.empty() && !playing_.load(std::memory_order_acquire)) std::fill_n(frame, format_.channels, 0.0f);        // `fill` called stop() a moment ago
        else std::copy_n(blocks_.next(), format_.channels, frame);
    }

    static thread_local const BlockPull* rendering;         // on this thread. A stop() from a `fill` has nobody to wait for, and would wait for itself
    const std::shared_ptr<Stage> stage_;
    const Format format_;
    std::atomic<bool> playing_{false};
    Blocks blocks_;
    Resampler resampler_;
    const Fold fold_;
    Voice voice_;                                           // last: it uses the rest, and ends first
};
thread_local const BlockPull* BlockPull::rendering = nullptr;
}  // namespace

std::unique_ptr<Pull> Pull::create(const Format& format, uint32_t block_frames, Fill fill) {
    if (!plays(format) || !block_frames || block_frames > kMostFrames || !fill) {
        NUE_LOGE("host_sound", "no sound of %u channels at %u Hz in blocks of %u frames", format.channels, format.rate, block_frames);
        return nullptr;
    }
    auto stage = open_stage();
    if (!stage) return nullptr;
    auto pull = std::make_unique<BlockPull>(std::move(stage), format, block_frames, std::move(fill));
    if (!pull->open()) return nullptr;
    return pull;
}

}  // namespace nue::legacy::host_sound
