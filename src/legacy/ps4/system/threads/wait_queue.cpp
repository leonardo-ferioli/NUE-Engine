// Parking a thread and waking it (wait_queue.hpp).
#include "threads/wait_queue.hpp"

#include "nue/core.h"

#include <algorithm>
#include <chrono>

namespace nue::legacy::ps4::system {

Parked park(Waiter& w, int64_t deadline) {
    constexpr int64_t kSlice = 3'600'000'000'000;                         // libraries add the wait to their clock: a very long one would overflow there
    Pthread& t = *w.thread;
    std::unique_lock lock(t.parking);
    t.asleep = true;
    if (t.suspended) t.unpark.notify_all();                               // who suspends it waits for this
    Parked how = Parked::Woken;
    while (!w.woken) {
        if (t.interrupted) { t.interrupted = false; how = Parked::Interrupted; break; }
        if (deadline == kForever) { t.unpark.wait(lock); continue; }
        const int64_t left = deadline - nue_time_ns();
        if (left <= 0) { how = Parked::TimedOut; break; }
        t.unpark.wait_for(lock, std::chrono::nanoseconds(std::min(left, kSlice)));
    }
    while (t.suspended) t.unpark.wait(lock);
    t.asleep = false;
    return how;
}

void wake(Waiter& w) {
    Pthread& t = *w.thread;                                               // read before the waiter is told: it may be gone after that
    { std::lock_guard lock(t.parking); w.woken = true; }
    t.unpark.notify_all();
}

}  // namespace nue::legacy::ps4::system
