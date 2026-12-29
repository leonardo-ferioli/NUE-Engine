// The console leads: it puts its sound into a ring when it has made it, and the mix thread plays the ring a little faster or slower, so that it neither runs dry nor over.
#include "nue_legacy/host_sound/output.hpp"

#include "layout/fold.hpp"
#include "layout/format.hpp"
#include "nue/core.h"
#include "push/length.hpp"
#include "push/level.hpp"
#include "push/pace.hpp"
#include "push/ring.hpp"
#include "push/source.hpp"
#include "resample/resampler.hpp"
#include "stage/voice.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <utility>

namespace nue::legacy::host_sound {
namespace {
constexpr double kLeast = 0.1;                              // seconds that the ring has room for at 48 kHz, for consoles that give much at once

class RingPush final : public Push {
public:
    RingPush(std::shared_ptr<Stage> stage, const Format& format, double latency)
        : stage_(std::move(stage)), channels_(format.channels), rate_(format.rate), ring_(format.channels, uint32_t(2 * std::max(latency, kLeast) * std::max(format.rate, 48000u))),
          length_(latency, stage_->request(), ring_.size()), source_(format.channels, ring_, length_), resampler_(format.channels, format.rate, stage_->rate),
          fold_(format.channels, stage_->channels) {}
    bool open() { return voice_.open(stage_, [](void* self, float* out, uint32_t frames) { static_cast<RingPush*>(self)->render(out, frames); }, this, "console, ring"); }

    // ---- the console's thread
    void push(std::span<const float> interleaved) override { write(interleaved.size(), [&](size_t i) { return sound(interleaved[i]); }); }
    void push(std::span<const int16_t> interleaved) override { write(interleaved.size(), [&](size_t i) { return float(interleaved[i]) / 32768; }); }
    void set_rate(uint32_t rate) override {
        if (plays(rate)) rate_.store(rate, std::memory_order_relaxed);
        else NUE_LOGW("host_sound", "no sound at %u Hz: it goes on at %u", rate, rate_.load(std::memory_order_relaxed));
    }

    // ---- any thread
    void set_level(float left, float right) override { left_.set(left); right_.set(right); }
    State state() const override {
        return {ring_.waiting(), speed_.load(std::memory_order_relaxed), lost_.load(std::memory_order_relaxed), silent_.load(std::memory_order_relaxed)};
    }

private:
    template <class Sample> void write(size_t samples, Sample&& sample) {
        const auto frames = uint32_t(std::min(samples / channels_, size_t(UINT32_MAX)));
        if (!frames) return;
        const auto rate = float(rate_.load(std::memory_order_relaxed));
        length_.pushed(double(frames) / rate);
        // While frames of a higher rate still wait, there are more of them in the same time, and the ring is not full yet.
        const uint64_t end = ring_.written();
        if (rate >= highest_ || end - ring_.waiting() >= highest_end_) highest_ = rate;
        if (rate == highest_) highest_end_ = end + frames;
        const uint32_t wanted = length_.frames(highest_);
        const uint64_t lost = ring_.write(frames, rate, wanted, 2 * wanted, sample);
        if (lost) lost_.fetch_add(lost, std::memory_order_relaxed);
    }
    void render(float* out, uint32_t frames) {
        const auto rate = float(rate_.load(std::memory_order_relaxed));
        if (source_.jumped()) pace_.restart();
        if (source_.plays()) pace_.next(double(ring_.waiting()) / rate, double(length_.frames(rate)) / rate, double(frames) / stage_->rate);
        const auto speed = float(pace_.speed());
        speed_.store(speed, std::memory_order_relaxed);
        float frame[kMostChannels];
        for (uint32_t i = 0; i < frames; ++i, out += stage_->channels) {
            resampler_.frame(speed, frame, [&](float* next) { return source_.next(next, rate); });
            fold_.frame(frame, out, left_.next(), right_.next());
        }
        silent_.store(source_.silent(), std::memory_order_relaxed);
    }

    const std::shared_ptr<Stage> stage_;
    const uint32_t channels_;
    std::atomic<uint32_t> rate_;
    Ring ring_;
    Length length_;
    float highest_ = 0;                                     // the console's thread: the highest rate in the ring, and where its frames end
    uint64_t highest_end_ = 0;
    Level left_, right_;
    std::atomic<float> speed_{1};
    std::atomic<uint64_t> lost_{0}, silent_{0};
    // The mix thread's
    Source source_;
    Pace pace_;
    Resampler resampler_;
    const Fold fold_;
    Voice voice_;                                           // last: it uses the rest, and ends first
};
}  // namespace

std::unique_ptr<Push> Push::create(const Format& format, uint32_t latency_ms) {
    if (!plays(format)) {
        NUE_LOGE("host_sound", "no sound of %u channels at %u Hz", format.channels, format.rate);
        return nullptr;
    }
    auto stage = open_stage();
    if (!stage) return nullptr;
    auto push = std::make_unique<RingPush>(std::move(stage), format, std::clamp(latency_ms, 1u, 1000u) / 1000.0);
    if (!push->open()) return nullptr;
    return push;
}

}  // namespace nue::legacy::host_sound
