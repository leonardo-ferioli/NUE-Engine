// Mutexes. Taking a free one is one compare and exchange, and giving back one that nobody waits for is one exchange. Whoever finds it taken spins a moment,
// says so in the state (kAwaited) and sleeps in the queue. The one that unlocks wakes the first in the queue but does not hand the mutex over: a running thread
// may take it first, and then the woken one says again that it waits. So the one that was woken must always look once more, even if its time is over, or the
// others in the queue would be forgotten.
#include "threads/mutex.hpp"
#include "threads/functions.hpp"
#include "threads/spin.hpp"
#include "threads/stable.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include "nue/core.h"

namespace nue::legacy::ps4::system::threads {
namespace {

constexpr int32_t kAdaptiveSpins = 2000, kSpins = 100;      // the second is no attribute: a host's way of sleeping costs more than a moment of waiting

int32_t set_up(uint64_t* mutex, const uint64_t* attr, const char* name) {
    if (!mutex) return kEINVAL;
    MutexAttributes a;
    if (attr) {
        const MutexAttributes* const given = mutex_attributes_of(attr);
        if (!given) return kEINVAL;
        a = *given;
        if (a.type < kErrorCheck || a.type > kAdaptive || a.protocol < kProtocolNone || a.protocol > kProtocolProtect) return kEINVAL;
    }
    Mutex* const m = stable<Mutex>().take();
    m->type = a.type;
    m->protocol = a.protocol;
    m->ceiling = a.ceiling;
    if (a.type == kAdaptive) m->spin_loops = kAdaptiveSpins;
    if (name) m->name = name;
    shared(mutex).store(reinterpret_cast<uint64_t>(m), std::memory_order_release);
    return 0;
}

bool try_lock(const Pthread& t, Mutex& m) {
    uint32_t free = 0;
    return m.state.compare_exchange_strong(free, t.id << 1, std::memory_order_acquire, std::memory_order_relaxed);
}
void wake_one(Mutex& m) { std::lock_guard lock(m.guard); wake_first(m.waiters); }

// The mutex is this thread's own already.
int32_t lock_again(Pthread& t, Mutex& m, int64_t deadline) {
    if (m.type == kRecursive) { ++m.again; return 0; }
    if (deadline == kForever) {
        if (m.type != kNormal) return kEDEADLK;
        NUE_LOGW("ps4", "thread \"%s\" locks a mutex (\"%s\") that it holds already, of the type that waits for ever", t.name.c_str(), m.name.c_str());
    }
    Waiter nobody(t);                                       // in no queue: only the deadline ends this
    while (park(nobody, deadline) != Parked::TimedOut) checkpoint(t);
    return kETIMEDOUT;
}

int32_t lock_later(Pthread& t, Mutex& m, int64_t deadline) {
    const uint32_t mine = t.id << 1;
    for (int32_t i = m.spin_loops > 0 ? m.spin_loops.load() : kSpins; i > 0; --i) {
        if (!m.state.load(std::memory_order_relaxed) && try_lock(t, m)) return 0;
        breathe();
    }
    for (int32_t i = m.yield_loops; i > 0; --i) {
        nue_thread_yield();
        if (try_lock(t, m)) return 0;
    }
    Waiter w(t);
    for (;;) {
        {
            std::lock_guard lock(m.guard);
            uint32_t seen = m.state.load(std::memory_order_relaxed);
            for (;;) {
                if (!seen) {
                    const uint32_t taken = mine | (m.waiters.empty() ? 0 : Mutex::kAwaited);
                    if (m.state.compare_exchange_weak(seen, taken, std::memory_order_acquire, std::memory_order_relaxed)) return 0;
                } else if ((seen & Mutex::kAwaited) || m.state.compare_exchange_weak(seen, seen | Mutex::kAwaited, std::memory_order_relaxed)) break;
            }
            w.woken = false;
            m.waiters.push(w);
        }
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) continue;
        const bool waited = LeaveQueue(m.guard, m.waiters, w).now();        // false: woken at the same moment, and so this thread's turn to look again
        if (how == Parked::TimedOut && waited) return kETIMEDOUT;
        if (how == Parked::Interrupted && t.attention.load(std::memory_order_relaxed)) {
            if (!waited) wake_one(m);                       // the handler that runs now may take long, or end the thread: the next one's turn
            checkpoint(t);
        }
    }
}

int32_t unlock(Pthread& t, Mutex& m) {
    if (m.owner() != t.id) return kEPERM;
    if (m.again) { --m.again; return 0; }
    if (m.state.exchange(0, std::memory_order_acq_rel) & Mutex::kAwaited) wake_one(m);
    return 0;
}

template <class Deadline> int32_t lock_until(uint64_t* mutex, const Deadline& deadline) {
    if (!mutex) return kEINVAL;
    Mutex* const m = mutex_of(mutex);
    if (!m) return kEINVAL;
    Pthread& t = self();
    checkpoint(t);
    if (try_lock(t, *m)) return 0;
    int64_t until = 0;
    if (const int32_t error = deadline(until)) return error;            // looked at only now: a title may give nonsense for a mutex that is free
    return lock_mutex(t, *m, until);
}

}  // namespace

void Mutex::renew() {
    state = 0;
    again = 0;
    type = kErrorCheck;
    protocol = kProtocolNone;
    ceiling = 0;
    spin_loops = yield_loops = 0;
    name.clear();
}

Mutex* mutex_of(uint64_t* variable) {
    return object_of<Mutex>(variable, kMutexDestroyed, [](Mutex& m, uint64_t initialiser) {
        if (initialiser != kMutexAdaptive) return;
        m.type = kAdaptive;
        m.spin_loops = kAdaptiveSpins;
    });
}

int32_t lock_mutex(Pthread& t, Mutex& m, int64_t deadline) {
    if (try_lock(t, m)) return 0;
    return m.owner() == t.id ? lock_again(t, m, deadline) : lock_later(t, m, deadline);
}
uint32_t let_go(Mutex& m) {
    const uint32_t again = m.again;
    m.again = 0;
    if (m.state.exchange(0, std::memory_order_acq_rel) & Mutex::kAwaited) wake_one(m);
    return again;
}
void take_back(Pthread& t, Mutex& m, uint32_t again) {
    lock_mutex(t, m);
    m.again = again;
}

int32_t mutex_init_named(uint64_t* mutex, const uint64_t* attr, const char* name) { return set_up(mutex, attr, name); }
int32_t pthread_mutex_init(uint64_t* mutex, const uint64_t* attr) { return set_up(mutex, attr, nullptr); }
int32_t pthread_mutex_destroy(uint64_t* mutex) {
    if (!mutex) return kEINVAL;
    std::atomic<uint64_t>& v = shared(mutex);
    uint64_t seen = v.load(std::memory_order_acquire);
    if (seen == kMutexDestroyed) return kEINVAL;
    if (seen < kMutexDestroyed) return 0;                               // a static initialiser that nobody has used: it can still be used
    Mutex& m = *object_at<Mutex>(seen);
    if (m.state.load(std::memory_order_acquire)) return kEBUSY;
    if (!v.compare_exchange_strong(seen, kMutexDestroyed)) return kEINVAL;
    std::unique_lock lock(m.guard);
    const bool nobody = m.waiters.empty();                              // else it stays as it is, with the threads that a mistake of the title leaves waiting
    lock.unlock();
    if (nobody) stable<Mutex>().give(&m);
    return 0;
}

int32_t pthread_mutex_lock(uint64_t* mutex) {
    return lock_until(mutex, [](int64_t& until) { until = kForever; return 0; });
}
int32_t pthread_mutex_timedlock(uint64_t* mutex, const Timespec* until) {
    return lock_until(mutex, [until](int64_t& at) -> int32_t {
        if (!valid(until)) return kEINVAL;
        at = deadline_of(*until);
        return 0;
    });
}
int32_t pthread_mutex_reltimedlock_np(uint64_t* mutex, uint32_t microseconds) {
    return lock_until(mutex, [microseconds](int64_t& at) { at = deadline_in(microseconds); return 0; });
}
int32_t pthread_mutex_trylock(uint64_t* mutex) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m) return kEINVAL;
    Pthread& t = self();
    checkpoint(t);
    if (try_lock(t, *m)) return 0;
    if (m->owner() != t.id || m->type != kRecursive) return kEBUSY;
    ++m->again;
    return 0;
}
int32_t pthread_mutex_unlock(uint64_t* mutex) {
    if (!mutex) return kEINVAL;
    const uint64_t v = shared(mutex).load(std::memory_order_acquire);
    if (v == kMutexDestroyed) return kEINVAL;
    if (v < kMutexDestroyed) return kEPERM;                             // nobody has ever locked it
    Pthread& t = self();
    const int32_t error = unlock(t, *object_at<Mutex>(v));
    checkpoint(t);
    return error;
}
int32_t pthread_mutex_isowned_np(uint64_t* mutex) {
    const uint64_t v = mutex ? shared(mutex).load(std::memory_order_acquire) : 0;
    return v > kMutexDestroyed && object_at<Mutex>(v)->owner() == self().id;
}

int32_t pthread_mutex_getspinloops_np(uint64_t* mutex, int32_t* count) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m || !count) return kEINVAL;
    *count = m->spin_loops;
    return 0;
}
int32_t pthread_mutex_setspinloops_np(uint64_t* mutex, int32_t count) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m) return kEINVAL;
    m->spin_loops = count;
    return 0;
}
int32_t pthread_mutex_getyieldloops_np(uint64_t* mutex, int32_t* count) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m || !count) return kEINVAL;
    *count = m->yield_loops;
    return 0;
}
int32_t pthread_mutex_setyieldloops_np(uint64_t* mutex, int32_t count) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m) return kEINVAL;
    m->yield_loops = count;
    return 0;
}
int32_t pthread_mutex_getprioceiling(uint64_t* mutex, int32_t* ceiling) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m || !ceiling || m->protocol != kProtocolProtect) return kEINVAL;
    *ceiling = m->ceiling;
    return 0;
}
int32_t pthread_mutex_setprioceiling(uint64_t* mutex, int32_t ceiling, int32_t* old) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m || m->protocol != kProtocolProtect || ceiling < kPriorityHighest || ceiling > kPriorityLowest) return kEINVAL;
    Pthread& t = self();
    const bool mine = m->owner() == t.id;                               // POSIX: it is locked for the change, unless this thread has it already
    if (!mine) if (const int32_t error = lock_mutex(t, *m)) return error;
    if (old) *old = m->ceiling;
    m->ceiling = ceiling;
    return mine ? 0 : unlock(t, *m);
}
int32_t pthread_mutex_setname_np(uint64_t* mutex, const char* name) {
    Mutex* const m = mutex ? mutex_of(mutex) : nullptr;
    if (!m) return kEINVAL;
    std::lock_guard lock(m->guard);
    m->name = name ? name : "";
    return 0;
}

}  // namespace nue::legacy::ps4::system::threads
