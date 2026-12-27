#include "nue_legacy/machine/clock.hpp"

#include <algorithm>

namespace nue::legacy::machine {

// With nothing armed the running code still comes back now and then: a program that waits for something that never comes must reach the machine, which can say so.
static constexpr uint64_t kLongest = 1u << 30;

void Clock::follow(uint64_t* now, uint64_t* deadline) {
    floor_ = this->now();
    now_ = now ? now : &own_now_;
    deadline_ = deadline ? deadline : &own_deadline_;
    if (!now) own_now_ = floor_;
}

uint64_t Clock::next() const { return events_.empty() ? UINT64_MAX : events_.front()->when_; }

void Clock::at(Event& event, uint64_t when) {
    if (event.armed_) std::erase(events_, &event);
    event.armed_ = true;
    event.when_ = when;
    event.order_ = ++order_;
    const auto place = std::upper_bound(events_.begin(), events_.end(), &event, [](const Event* a, const Event* b) {
        return a->when_ != b->when_ ? a->when_ < b->when_ : a->order_ < b->order_;
    });
    events_.insert(place, &event);
    if (when < *deadline_) *deadline_ = when;
}

void Clock::cancel(Event& event) {
    if (!event.armed_) return;
    std::erase(events_, &event);
    event.armed_ = false;
}

uint64_t Clock::service() {
    while (!events_.empty() && events_.front()->when_ <= now()) {
        Event* event = events_.front();
        events_.erase(events_.begin());
        event->armed_ = false;
        event->action_(event->when_);
    }
    return *deadline_ = std::min(next(), now() + kLongest);
}

bool Clock::skip() {
    if (events_.empty()) return false;
    const uint64_t time = now(), when = events_.front()->when_;
    if (when > time) *now_ = when;
    service();
    return true;
}

}  // namespace nue::legacy::machine
