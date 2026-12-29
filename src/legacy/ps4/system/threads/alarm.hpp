// What a parked thread sleeps on: a condition variable whose timed waits are short when they are asked to be. That of Windows counts in ticks of the system's
// clock, which are 15.6 ms long unless the program asks for finer ones, and titles wait for one or two milliseconds many times a frame.
#pragma once
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <utility>

namespace nue::legacy::ps4::system {

class Alarm {
public:
    Alarm() = default;
    Alarm(const Alarm&) = delete;
    Alarm& operator=(const Alarm&) = delete;
    // As those of std::condition_variable, except that whoever notifies has held the mutex since it changed what is waited for, or holds it still.
    void notify_all();
    void wait(std::unique_lock<std::mutex>& lock) { condition_.wait(lock); }
    template <class Predicate> bool wait_for(std::unique_lock<std::mutex>& lock, std::chrono::nanoseconds time, Predicate&& come) {
        return condition_.wait_for(lock, time, std::forward<Predicate>(come));
    }
    // Only one thread may do this, always the same. It may come back early; not much later than half a millisecond too late if a processor is free.
    void sleep_for(std::unique_lock<std::mutex>& lock, int64_t nanoseconds);
private:
    std::condition_variable condition_;
#if defined(_WIN32)
    std::atomic<bool> by_timer_{false};
    void* event_ = nullptr;                                 // both stay for as long as the object, which is for ever (stable.hpp)
    void* timer_ = nullptr;
    bool tried_ = false;
#endif
};

}  // namespace nue::legacy::ps4::system
