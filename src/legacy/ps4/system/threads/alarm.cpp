// Sleeping with a deadline (alarm.hpp).
#include "threads/alarm.hpp"

#include <algorithm>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
#endif

namespace nue::legacy::ps4::system {
namespace { constexpr int64_t kLongest = 3'600'000'000'000; }             // libraries add the wait to their clock: a very long one would overflow there

#if defined(_WIN32)

void Alarm::notify_all() {
    condition_.notify_all();
    if (by_timer_.load(std::memory_order_acquire)) SetEvent(event_);
}

void Alarm::sleep_for(std::unique_lock<std::mutex>& lock, int64_t nanoseconds) {
    if (!tried_) {
        tried_ = true;
        timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);       // Windows 10 1803 and later
        if (timer_) event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    }
    constexpr int64_t kTick = 20'000'000;                   // no tick is longer. A long wait sleeps on the condition until so long before its end
    LARGE_INTEGER due;
    due.QuadPart = -std::max<int64_t>(nanoseconds / 100, 1);
    if (!event_ || nanoseconds > 2 * kTick || !SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) {
        condition_.wait_for(lock, std::chrono::nanoseconds(std::min(event_ && nanoseconds > 2 * kTick ? nanoseconds - kTick : nanoseconds, kLongest)));
        return;
    }
    by_timer_.store(true, std::memory_order_release);       // with the mutex: whoever changes something after this sees it
    lock.unlock();
    const HANDLE both[] = {event_, timer_};
    WaitForMultipleObjects(2, both, FALSE, INFINITE);
    lock.lock();
    by_timer_.store(false, std::memory_order_release);      // an event that comes now ends the next sleep early, which is allowed
}

#else

void Alarm::notify_all() { condition_.notify_all(); }
void Alarm::sleep_for(std::unique_lock<std::mutex>& lock, int64_t nanoseconds) {
    condition_.wait_for(lock, std::chrono::nanoseconds(std::min(nanoseconds, kLongest)));
}

#endif
}  // namespace nue::legacy::ps4::system
