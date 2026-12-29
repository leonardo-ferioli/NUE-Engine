#if !defined(_WIN32)
#include "ticker/alarm.hpp"

namespace nue::legacy::host_sound {

Alarm::Alarm() = default;
Alarm::~Alarm() = default;

void Alarm::end() {
    { std::lock_guard lock(mutex_); ended_ = true; }
    change_.notify_all();
}

bool Alarm::wait_until(std::chrono::steady_clock::time_point when) {
    std::unique_lock lock(mutex_);
    return !change_.wait_until(lock, when, [this] { return ended_; });
}

}  // namespace nue::legacy::host_sound
#endif
