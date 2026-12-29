// Waits for a moment of the steady clock, or until another thread says that it is over.
#pragma once
#include <chrono>
#if !defined(_WIN32)
#include <condition_variable>
#include <mutex>
#endif

namespace nue::legacy::host_sound {

class Alarm {
public:
    Alarm();
    ~Alarm();
    Alarm(const Alarm&) = delete;
    Alarm& operator=(const Alarm&) = delete;
    bool wait_until(std::chrono::steady_clock::time_point when);             // false: end() was called. A moment that is over does not wait
    void end();
private:
#if defined(_WIN32)
    void* ended_ = nullptr;                                 // an event
    void* timer_ = nullptr;
#else
    std::mutex mutex_;
    std::condition_variable change_;
    bool ended_ = false;
#endif
};

}  // namespace nue::legacy::host_sound
