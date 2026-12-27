#include "nue_legacy/mips/clock.hpp"

#include <algorithm>

namespace nue::legacy::mips {

// With nothing armed a slice still ends: a program that waits for something that never comes must reach the kernel, which can say so.
static constexpr uint64_t kLongest = 1u << 30;

void Clock::open() {
    const uint64_t time = now();
    const uint64_t end = events_.empty() ? time + kLongest : std::min(events_.front()->when_, time + kLongest);
    slice_.end = end;
    slice_.left = int64_t(end) - int64_t(time);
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
    if (when < slice_.end) open();
}

void Clock::cancel(Event& event) {
    if (!event.armed_) return;
    std::erase(events_, &event);
    event.armed_ = false;
}

void Clock::service() {
    const uint64_t time = now();
    while (!events_.empty() && events_.front()->when_ <= time) {
        Event* event = events_.front();
        events_.erase(events_.begin());
        event->armed_ = false;
        event->action_(event->when_);
    }
    open();
}

bool Clock::skip() {
    if (events_.empty()) return false;
    const uint64_t time = now(), when = events_.front()->when_;
    if (when > time) spend(when - time);
    service();
    return true;
}

}  // namespace nue::legacy::mips
