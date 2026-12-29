// Condition variables. Who waits is in the queue before the mutex is free, so no signal that follows a change made under the mutex can miss it. The first in
// the queue is woken first. A signal that finds nobody costs one read.
#include "threads/functions.hpp"
#include "threads/mutex.hpp"
#include "threads/stable.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::threads {
namespace {

constexpr uint64_t kCondDestroyed = 1;                      // and 0: the static initialiser

struct ConditionAttributes {
    int32_t clock = 0;
    void renew() { clock = 0; }
};
ConditionAttributes* attributes(const uint64_t* variable) { return variable ? object_at<ConditionAttributes>(*variable) : nullptr; }

struct Condition {
    std::mutex guard;
    WaitQueue waiters;
    std::atomic<uint32_t> waiting{0};                       // how many are in the queue
    int32_t clock = 0;
    std::string name;
    void renew() { waiting = 0; clock = 0; name.clear(); }
};
Condition* condition_of(uint64_t* variable) { return variable ? object_of<Condition>(variable, kCondDestroyed, [](Condition&, uint64_t) {}) : nullptr; }

// Its place in the queue, for as long as it waits.
class Place {
public:
    Place(Condition& c, Waiter& w) : c_(c), w_(w) {
        std::lock_guard lock(c_.guard);
        c_.waiters.push(w_);
        c_.waiting.fetch_add(1, std::memory_order_relaxed);         // whoever unlocks the mutex after this shows it to those that lock it next
    }
    ~Place() { leave(); }
    bool leave() {                                          // true: nobody has woken it
        std::lock_guard lock(c_.guard);
        if (!w_.queued) return false;
        c_.waiters.remove(w_);
        c_.waiting.fetch_sub(1, std::memory_order_relaxed);
        return true;
    }
private:
    Condition& c_;
    Waiter& w_;
};
void wake_one(Condition& c, Waiter& w) {                    // with the guard
    c.waiters.remove(w);
    c.waiting.fetch_sub(1, std::memory_order_relaxed);
    wake(w);
}

bool wants_cancel(const Pthread& t) { return t.cancel_pending.load(std::memory_order_acquire) && t.cancel_enabled && !t.exiting; }

int32_t wait(Condition& c, uint64_t* mutex, int64_t deadline) {
    if (!mutex) return kEINVAL;
    const uint64_t v = shared(mutex).load(std::memory_order_acquire);
    if (v == kMutexDestroyed) return kEINVAL;
    Pthread& t = self();
    Mutex* const m = object_at<Mutex>(v);
    if (v < kMutexDestroyed || m->owner() != t.id) return kEPERM;
    cancellation_point(t);

    int32_t result = 0;
    Waiter w(t);
    Place place(c, w);
    const uint32_t again = let_go(*m);
    for (;;) {
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) break;
        if (how == Parked::TimedOut) {
            if (place.leave()) result = kETIMEDOUT;         // else a signal came at the last moment, and it is this thread's
            break;
        }
        // A signal that has reached this thread already is not lost: then the wait ends well, and the thread at its next cancellation point.
        if (wants_cancel(t)) {
            const bool ends = place.leave();
            take_back(t, *m, again);                        // its cleanup handlers find the mutex locked
            if (ends) cancellation_point(t);
            return 0;
        }
        checkpoint(t);                                      // it stays in the queue while a handler runs
    }
    take_back(t, *m, again);
    return result;
}

}  // namespace

int32_t cond_init_named(uint64_t* cond, const uint64_t* attr, const char* name) {
    if (!cond) return kEINVAL;
    Condition* const c = stable<Condition>().take();
    if (attr && attributes(attr)) c->clock = attributes(attr)->clock;
    if (name) c->name = name;
    shared(cond).store(reinterpret_cast<uint64_t>(c), std::memory_order_release);
    return 0;
}
int32_t pthread_cond_init(uint64_t* cond, const uint64_t* attr) { return cond_init_named(cond, attr, nullptr); }
int32_t pthread_cond_destroy(uint64_t* cond) {
    if (!cond) return kEINVAL;
    const uint64_t v = shared(cond).load(std::memory_order_acquire);
    if (v == kCondDestroyed) return kEINVAL;
    if (!v) return 0;                                       // never used: the static initialiser is still good
    Condition& c = *object_at<Condition>(v);
    shared(cond).store(kCondDestroyed, std::memory_order_release);
    std::unique_lock lock(c.guard);                         // POSIX lets it go right after a broadcast: the one that is waking them finishes first
    const bool nobody = c.waiters.empty();                  // somebody that waits on it now waits for ever, and the object stays with it
    lock.unlock();
    if (nobody) stable<Condition>().give(&c);
    return 0;
}

int32_t pthread_cond_wait(uint64_t* cond, uint64_t* mutex) {
    Condition* const c = condition_of(cond);
    return c ? wait(*c, mutex, kForever) : kEINVAL;
}
int32_t pthread_cond_timedwait(uint64_t* cond, uint64_t* mutex, const Timespec* until) {
    if (!valid(until)) return kEINVAL;
    Condition* const c = condition_of(cond);
    return c ? wait(*c, mutex, deadline_of(*until, c->clock)) : kEINVAL;
}
int32_t pthread_cond_reltimedwait_np(uint64_t* cond, uint64_t* mutex, uint32_t microseconds) {
    Condition* const c = condition_of(cond);
    return c ? wait(*c, mutex, deadline_in(microseconds)) : kEINVAL;
}

int32_t pthread_cond_signal(uint64_t* cond) {
    Condition* const c = condition_of(cond);
    if (!c) return kEINVAL;
    checkpoint(self());
    if (!c->waiting.load(std::memory_order_acquire)) return 0;
    std::lock_guard lock(c->guard);
    if (Waiter* const w = c->waiters.front()) wake_one(*c, *w);
    return 0;
}
int32_t pthread_cond_broadcast(uint64_t* cond) {
    Condition* const c = condition_of(cond);
    if (!c) return kEINVAL;
    checkpoint(self());
    if (!c->waiting.load(std::memory_order_acquire)) return 0;
    std::lock_guard lock(c->guard);
    while (Waiter* const w = c->waiters.front()) wake_one(*c, *w);
    return 0;
}
int32_t pthread_cond_signalto_np(uint64_t* cond, uint64_t thread) {
    Condition* const c = condition_of(cond);
    if (!c) return kEINVAL;
    checkpoint(self());
    Pthread* const t = from_handle(thread);
    if (!t) return kESRCH;
    std::lock_guard lock(c->guard);
    for (Waiter* w = c->waiters.front(); w; w = w->next) if (w->thread == t) { wake_one(*c, *w); return 0; }
    return 1;                                               // it does not wait here
}
int32_t pthread_cond_setname_np(uint64_t* cond, const char* name) {
    Condition* const c = condition_of(cond);
    if (!c) return kEINVAL;
    std::lock_guard lock(c->guard);
    c->name = name ? name : "";
    return 0;
}

int32_t pthread_condattr_init(uint64_t* attr) {
    if (!attr) return kEINVAL;
    *attr = reinterpret_cast<uint64_t>(stable<ConditionAttributes>().take());
    return 0;
}
int32_t pthread_condattr_destroy(uint64_t* attr) {
    ConditionAttributes* const a = attributes(attr);
    if (!a) return kEINVAL;
    *attr = 0;
    stable<ConditionAttributes>().give(a);
    return 0;
}
int32_t pthread_condattr_getclock(const uint64_t* attr, int32_t* clock) {
    const ConditionAttributes* const a = attributes(attr);
    if (!a || !clock) return kEINVAL;
    *clock = a->clock;
    return 0;
}
int32_t pthread_condattr_setclock(uint64_t* attr, int32_t clock) {
    ConditionAttributes* const a = attributes(attr);
    if (!a || (clock != 0 && clock != 1 && clock != 2 && clock != 4)) return kEINVAL;       // the time of day, two of the process's own, the machine's
    a->clock = clock;
    return 0;
}
int32_t pthread_condattr_getpshared(const uint64_t* attr, int32_t* shared) {
    if (!attributes(attr) || !shared) return kEINVAL;
    *shared = 0;
    return 0;
}
int32_t pthread_condattr_setpshared(uint64_t* attr, int32_t shared) { return attributes(attr) && shared == 0 ? 0 : kEINVAL; }

}  // namespace nue::legacy::ps4::system::threads
