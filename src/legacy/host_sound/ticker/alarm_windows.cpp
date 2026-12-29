// Windows rounds a wait up to its timer's period, 15.6 ms unless somebody asked for less, and a console's audio frame has 3. A high-resolution timer (Windows 10 1803) does not
// round and changes nothing for the rest of the system.
#if defined(_WIN32)
#include "ticker/alarm.hpp"

#include <algorithm>
#include <cstdint>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x2
#endif

namespace nue::legacy::host_sound {

Alarm::Alarm() : ended_(::CreateEventW(nullptr, TRUE, FALSE, nullptr)), timer_(::CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {
    if (!timer_) timer_ = ::CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
}

Alarm::~Alarm() {
    if (timer_) ::CloseHandle(timer_);
    if (ended_) ::CloseHandle(ended_);
}

void Alarm::end() { ::SetEvent(ended_); }

bool Alarm::wait_until(std::chrono::steady_clock::time_point when) {
    for (;;) {
        const int64_t left = std::chrono::duration_cast<std::chrono::nanoseconds>(when - std::chrono::steady_clock::now()).count();
        if (left <= 0) return ::WaitForSingleObject(ended_, 0) != WAIT_OBJECT_0;
        LARGE_INTEGER due;
        due.QuadPart = -((left + 99) / 100);                // from now, in units of 100 ns
        if (timer_ && ::SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) {
            const HANDLE both[2] = {ended_, timer_};
            if (::WaitForMultipleObjects(2, both, FALSE, INFINITE) == WAIT_OBJECT_0) return false;
        } else if (::WaitForSingleObject(ended_, DWORD(std::min<int64_t>((left + 999999) / 1000000, 60000))) == WAIT_OBJECT_0) {
            return false;
        }
    }
}

}  // namespace nue::legacy::host_sound
#endif
