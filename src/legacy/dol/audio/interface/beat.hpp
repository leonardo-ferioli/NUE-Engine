// Something that the sound hardware does after every so many frames, at the exact ticks of the audio clock however late the guest looks at its events.
#pragma once
#include "common/audio_clock.hpp"
#include "nue_legacy/dol/bridge/bus.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace nue::legacy::dol::audio {

class Beat {
public:
    Beat(Clock& clock, uint32_t frames, std::function<void()> action) : clock_(clock), frames_(frames), action_(std::move(action)), period_(frame_period(clock.rate(), 48000)) {}
    ~Beat() { stop(); }
    Beat(const Beat&) = delete;
    Beat& operator=(const Beat&) = delete;

    void start() {                                                  // the first beat is due after `frames`
        stop();
        base_ = clock_.now();
        beats_ = 0;
        next();
    }
    void stop() {
        if (event_) clock_.cancel(event_);
        event_ = 0;
    }
    bool running() const { return event_ != 0; }
    void set_rate(uint32_t nominal) {                               // the frames after the last beat have the new length
        const FramePeriod period = frame_period(clock_.rate(), nominal);
        if (running()) {
            stop();
            base_ += ticks_of(period_, beats_ * frames_);
            beats_ = 0;
            period_ = period;
            next();
        }
        period_ = period;
    }

private:
    void next() {
        const uint64_t due = base_ + ticks_of(period_, (beats_ + 1) * frames_);
        event_ = clock_.at(std::max(due, clock_.now()), [this] {
            ++beats_;
            next();                                                 // before the action, which may stop it
            action_();
        });
    }
    Clock& clock_;
    const uint32_t frames_;
    const std::function<void()> action_;
    FramePeriod period_;
    uint64_t base_ = 0, beats_ = 0;
    Clock::Event event_ = 0;
};

}  // namespace nue::legacy::dol::audio
