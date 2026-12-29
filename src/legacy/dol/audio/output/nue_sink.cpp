// The console's two sounds, each on a voice of its own in NUE's mixer: what the game mixed, and what the disc plays, with its levels. A voice is made with its first sound, and
// only if the console's clock goes at the pace of the world (pace.hpp).
#include "output/nue_sink.hpp"

#include "common/audio_clock.hpp"
#include "nue_legacy/host_sound/output.hpp"
#include "output/pace.hpp"

#include <chrono>
#include <utility>

namespace nue::legacy::dol {
namespace audio {

uint32_t true_rate(uint64_t clock_rate, uint32_t nominal) {
    const FramePeriod period = frame_period(clock_rate, nominal);
    return uint32_t((clock_rate * period.frames + period.ticks / 2) / period.ticks);
}

namespace {
class Voice {
public:
    void push(std::span<const int16_t> stereo, uint32_t rate) {
        if (!push_) push_ = host_sound::Push::create({2, rate});
        else if (rate != rate_) push_->set_rate(rate);
        rate_ = rate;
        push_->push(stereo);
    }
    void level(float left, float right) {
        if (!push_ || (left == left_ && right == right_)) return;
        push_->set_level(left_ = left, right_ = right);
    }
private:
    std::unique_ptr<host_sound::Push> push_;
    uint32_t rate_ = 0;
    float left_ = 1, right_ = 1;
};

class NueSink final : public SoundSink {
public:
    NueSink(Clock& clock, std::function<uint64_t()> host_ns) : clock_(clock), host_ns_(std::move(host_ns)) { real(); }

    void push(std::span<const int16_t> stereo, uint32_t rate) override {
        if (real()) mixed_.push(stereo, true_rate(clock_.rate(), rate));
    }
    void stream(std::span<const int16_t> stereo, uint32_t rate, float left, float right) override {
        if (!real()) return;
        disc_.push(stereo, true_rate(clock_.rate(), rate));
        disc_.level(left, right);
    }
private:
    bool real() { return pace_.real(clock_.now(), clock_.rate(), host_ns_()); }
    Clock& clock_;
    const std::function<uint64_t()> host_ns_;
    Pace pace_;
    Voice mixed_, disc_;
};
}  // namespace

std::unique_ptr<SoundSink> make_nue_sink(Clock& clock, std::function<uint64_t()> host_ns) { return std::make_unique<NueSink>(clock, std::move(host_ns)); }

}  // namespace audio

std::unique_ptr<SoundSink> make_nue_sink(Clock& clock) {
    return audio::make_nue_sink(clock, [] {
        return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    });
}

}  // namespace nue::legacy::dol
