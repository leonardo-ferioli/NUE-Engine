// POSIX semaphores, under their own names (-1 and errno) and as scePthreadSem... (kernel errors). The title's sem_t holds a pointer to the object.
#include "sync/functions.hpp"
#include "sync/objects.hpp"
#include "sync/posix_semaphore.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"

namespace nue::legacy::ps4::system::sync {
namespace {

using threads::object_at;
using threads::shared;
using threads::stable;

int32_t posix(int32_t errno_number) { return errno_number ? posix_error(errno_number) : 0; }

PosixSemaphore* semaphore_of(uint64_t* variable) { return variable ? object_at<PosixSemaphore>(shared(variable).load(std::memory_order_acquire)) : nullptr; }

bool wants_cancel(const Pthread& t) { return t.cancel_pending.load(std::memory_order_acquire) && t.cancel_enabled && !t.exiting; }

// `deadline` is asked only when there is nothing to take, as on the console: a moment that is none does not matter before. It answers -1 for one of those.
template <class Deadline> int32_t wait(uint64_t* variable, Deadline deadline) {
    PosixSemaphore* const s = semaphore_of(variable);
    if (!s) return kEINVAL;
    Pthread& t = self();
    cancellation_point(t);
    Waiter w(t);
    int64_t until;
    {
        std::lock_guard lock(s->guard);
        if (s->units) { --s->units; return 0; }
        until = deadline();
        if (until < 0) return kEINVAL;
        s->waiters.push(w);
    }
    LeaveQueue leave(s->guard, s->waiters, w);
    for (;;) {
        const Parked how = park(w, until);
        if (how == Parked::Woken) return 0;
        if (how == Parked::TimedOut) return leave.now() ? kETIMEDOUT : 0;
        if (wants_cancel(t)) {
            if (!leave.now()) return 0;                                     // the unit is this thread's already: it ends at its next cancellation point
            cancellation_point(t);
            return kEINTR;
        }
        checkpoint(t);
    }
}
int64_t for_ever() { return kForever; }

int32_t wait_until(uint64_t* sem, const Timespec* moment) {
    if (!moment) return wait(sem, &for_ever);
    return wait(sem, [moment]() -> int64_t {
        if (moment->nanoseconds < 0 || moment->nanoseconds >= 1'000'000'000) return -1;
        return moment->seconds < 0 ? 0 : threads::deadline_of(*moment);
    });
}
int32_t wait_for(uint64_t* sem, uint32_t microseconds) {
    const int64_t until = threads::deadline_in(microseconds);
    return wait(sem, [until] { return until; });
}

int32_t try_wait(uint64_t* sem) {
    PosixSemaphore* const s = semaphore_of(sem);
    if (!s) return kEINVAL;
    std::lock_guard lock(s->guard);
    if (!s->units) return kEAGAIN;
    --s->units;
    return 0;
}

int32_t post(uint64_t* sem) {
    PosixSemaphore* const s = semaphore_of(sem);
    if (!s) return kEINVAL;
    checkpoint(self());
    std::lock_guard lock(s->guard);
    if (wake_first(s->waiters)) return 0;
    if (s->units == kMostUnits) return kEOVERFLOW;
    ++s->units;
    return 0;
}

int32_t units_of(uint64_t* sem, int32_t* units) {
    PosixSemaphore* const s = semaphore_of(sem);
    if (!s || !units) return kEINVAL;
    std::lock_guard lock(s->guard);
    *units = int32_t(s->units);
    return 0;
}

int32_t destroy(uint64_t* sem) {
    const PosixSemaphore* const s = semaphore_of(sem);
    if (!s || s->named) return kEINVAL;                                     // one from sem_open is closed
    end_semaphore(sem);
    return 0;
}

}  // namespace

int32_t make_semaphore(uint64_t* variable, uint32_t units, const char* name, bool named) {
    if (!variable || units > kMostUnits) return kEINVAL;
    PosixSemaphore* const s = stable<PosixSemaphore>().take();
    s->units = units;
    s->named = named;
    if (name) s->name = name;
    shared(variable).store(reinterpret_cast<uint64_t>(s), std::memory_order_release);
    return 0;
}
void end_semaphore(uint64_t* variable) {
    PosixSemaphore* const s = object_at<PosixSemaphore>(shared(variable).exchange(0, std::memory_order_acq_rel));
    if (!s) return;
    std::unique_lock lock(s->guard);                                        // whoever posted last may still be on its way out
    const bool nobody = s->waiters.empty();                                 // somebody that waits on it now waits for ever, and the object stays with it
    lock.unlock();
    if (nobody) stable<PosixSemaphore>().give(s);
}

int32_t sem_init(uint64_t* sem, int32_t, uint32_t units) { return posix(make_semaphore(sem, units, nullptr)); }
int32_t sem_destroy(uint64_t* sem) { return posix(destroy(sem)); }
int32_t sem_wait(uint64_t* sem) { return posix(wait(sem, &for_ever)); }
int32_t sem_trywait(uint64_t* sem) { return posix(try_wait(sem)); }
int32_t sem_timedwait(uint64_t* sem, const Timespec* until) { return posix(wait_until(sem, until)); }
int32_t sem_reltimedwait_np(uint64_t* sem, uint32_t microseconds) { return posix(wait_for(sem, microseconds)); }
int32_t sem_post(uint64_t* sem) { return posix(post(sem)); }
int32_t sem_getvalue(uint64_t* sem, int32_t* units) { return posix(units_of(sem, units)); }
int32_t sem_setname(uint64_t* sem, const char* name) {
    PosixSemaphore* const s = semaphore_of(sem);
    if (!s) return posix(kEINVAL);
    std::lock_guard lock(s->guard);
    s->name = name ? name : "";
    return 0;
}

int32_t scePthreadSemInit(uint64_t* sem, int32_t flag, uint32_t units, const char* name) { return sce(flag ? kEINVAL : make_semaphore(sem, units, name)); }
int32_t scePthreadSemDestroy(uint64_t* sem) { return sce(destroy(sem)); }
int32_t scePthreadSemWait(uint64_t* sem) { return sce(wait(sem, &for_ever)); }
int32_t scePthreadSemTrywait(uint64_t* sem) { return sce(try_wait(sem)); }
int32_t scePthreadSemTimedwait(uint64_t* sem, uint32_t microseconds) { return sce(wait_for(sem, microseconds)); }
int32_t scePthreadSemPost(uint64_t* sem) { return sce(post(sem)); }
int32_t scePthreadSemGetvalue(uint64_t* sem, int32_t* units) { return sce(units_of(sem, units)); }

}  // namespace nue::legacy::ps4::system::sync
