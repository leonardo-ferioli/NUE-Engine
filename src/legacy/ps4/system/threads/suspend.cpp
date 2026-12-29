// Stopping threads and letting them go on. A thread stops at its next call of the system, or where it already waits: the host's threads are never stopped from
// outside, since one that holds a lock of the host would take everybody with it.
#include "threads/functions.hpp"
#include "threads/life.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include <chrono>

namespace nue::legacy::ps4::system::threads {

int32_t suspend(Pthread& t) {
    // On the console it is at rest when this returns. One that calculates for long without calling the system is not waited for.
    constexpr std::chrono::milliseconds kPatience{20};
    std::unique_lock lock(t.parking);
    t.suspended = true;
    t.attention = 1;
    t.unpark.wait_for(lock, kPatience, [&t] { return t.asleep || t.finished || !t.suspended; });
    return 0;
}
void resume(Pthread& t) {
    { std::lock_guard lock(t.parking); t.suspended = false; }
    t.unpark.notify_all();
}

int32_t pthread_suspend_np(uint64_t thread) {
    if (thread == pthread_self()) return kEDEADLK;
    Pthread* const t = from_handle(thread);
    return t ? suspend(*t) : kESRCH;
}
int32_t pthread_resume_np(uint64_t thread) {
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    resume(*t);
    return 0;
}
void pthread_suspend_all_np() {
    Pthread& me = self();
    for (Pthread* const t : everybody()) if (t != &me) suspend(*t);
}
void pthread_resume_all_np() { for (Pthread* const t : everybody()) resume(*t); }
int32_t pthread_single_np() { pthread_suspend_all_np(); return 0; }         // "one thread at a time" is that the others stand still
int32_t pthread_multi_np() { pthread_resume_all_np(); return 0; }

}  // namespace nue::legacy::ps4::system::threads
