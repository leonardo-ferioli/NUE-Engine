#include "nue_legacy/xbox/clock.hpp"

#include "nue/core.h"

#include <algorithm>
#include <chrono>

namespace nue::legacy::xbox {

HostClock::HostClock() : start_(uint64_t(nue_time_ns())) {}
uint64_t HostClock::now() { return uint64_t(nue_time_ns()) - start_; }
void HostClock::wait(std::unique_lock<std::mutex>& lock, std::condition_variable& changed, uint64_t until) {
    if (until == kForever) return changed.wait(lock);
    const uint64_t t = now();
    if (until > t) changed.wait_for(lock, std::chrono::nanoseconds(std::min<uint64_t>(until - t, 1'000'000'000)));
}

uint64_t StepClock::now() { std::lock_guard<std::mutex> lock(mutex_); return now_; }
void StepClock::step() { std::lock_guard<std::mutex> lock(mutex_); now_ += step_ns_; }
void StepClock::wait(std::unique_lock<std::mutex>& lock, std::condition_variable& changed, uint64_t until) {
    if (until == kForever) { changed.wait_for(lock, std::chrono::seconds(1)); return; }     // only another host thread can bring something
    std::lock_guard<std::mutex> own(mutex_);
    now_ = std::max(now_, until);
}

}  // namespace nue::legacy::xbox
