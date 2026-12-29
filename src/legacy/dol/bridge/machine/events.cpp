#include "machine/clock.hpp"
#include "machine/note.hpp"

namespace nue::legacy::dol::bridge {

Clock::Event Events::add(uint64_t time, std::function<void()> action) {
    std::lock_guard<std::mutex> lock(mutex_);
    waiting_.emplace(std::pair{time, ++last_}, std::move(action));
    settle();
    return last_;
}

void Events::remove(Clock::Event event) {
    std::function<void()> dropped;                              // what it holds is destroyed after the lock is gone
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto e = waiting_.begin(); e != waiting_.end(); ++e) {
        if (e->first.second != event) continue;
        dropped = std::move(e->second);
        waiting_.erase(e);
        settle();
        return;
    }
}

bool Events::take(uint64_t until, uint64_t& time, std::function<void()>& action) {
    if (next() > until) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (waiting_.empty() || waiting_.begin()->first.first > until) return false;
    time = waiting_.begin()->first.first;
    action = std::move(waiting_.begin()->second);
    waiting_.erase(waiting_.begin());
    settle();
    return true;
}

void GuestClock::run_due() {
    constexpr int kMostAtOnce = 65536;                          // an action that asks for "now" again and again must not hold the guest for ever
    if (running_) return;
    running_ = true;
    const uint64_t until = horizon();
    uint64_t time = 0;
    std::function<void()> action;
    int n = 0;
    for (; n < kMostAtOnce && events_.take(until, time, action); ++n) {
        reached(time);
        action();
        action = nullptr;                                       // what it holds goes now, and not under the lock of the next one
    }
    if (n == kMostAtOnce) DOL_BRIDGE_LOG(NUE_LOG_ERROR, "%d events were due at once: one of them asks for the present time over and over", n);
    reached(until);
    running_ = false;
}

}  // namespace nue::legacy::dol::bridge
