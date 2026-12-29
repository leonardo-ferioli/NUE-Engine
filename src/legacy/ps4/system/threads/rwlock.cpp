// Reader-writer locks. The state is one number: the readers, a bit for the writer, and two bits that say that somebody waits. Taking and giving back what
// nobody waits for is one exchange. Writers go before readers that come later, except those that hold a lock for reading already: one that waited behind a
// writer that waits for it would stop both.
#include "threads/functions.hpp"
#include "threads/spin.hpp"
#include "threads/stable.hpp"
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::threads {
namespace {

constexpr uint64_t kLockDestroyed = 1;                      // and 0: the static initialiser
constexpr uint32_t kWriter = 0x80000000u, kWritersWait = 0x40000000u, kReadersWait = 0x20000000u, kReaders = 0x1FFFFFFFu;

struct LockAttributes {
    int32_t type = 0;
    void renew() { type = 0; }
};
LockAttributes* attributes(const uint64_t* variable) { return variable ? object_at<LockAttributes>(*variable) : nullptr; }

struct Rwlock {
    std::atomic<uint32_t> state{0}, writer{0};              // writer: the number of the thread that has it for writing
    std::mutex guard;                                       // for the queues, and for setting the two bits
    WaitQueue readers, writers;
    uint32_t writers_waiting = 0;                           // in the queue, or woken and about to look
    std::string name;
    void renew() { state = writer = 0; writers_waiting = 0; name.clear(); }
};
Rwlock* lock_of(uint64_t* variable) { return variable ? object_of<Rwlock>(variable, kLockDestroyed, [](Rwlock&, uint64_t) {}) : nullptr; }

bool try_read(Pthread& t, Rwlock& l) {
    const uint32_t closed = t.read_locks ? kWriter : kWriter | kWritersWait;
    uint32_t seen = l.state.load(std::memory_order_relaxed);
    while (!(seen & closed)) {
        if (l.state.compare_exchange_weak(seen, seen + 1, std::memory_order_acquire, std::memory_order_relaxed)) { ++t.read_locks; return true; }
    }
    return false;
}
bool try_write(const Pthread& t, Rwlock& l) {
    uint32_t seen = l.state.load(std::memory_order_relaxed);
    while (!(seen & (kWriter | kReaders))) {
        if (!l.state.compare_exchange_weak(seen, seen | kWriter, std::memory_order_acquire, std::memory_order_relaxed)) continue;
        l.writer.store(t.id, std::memory_order_relaxed);
        return true;
    }
    return false;
}

// Somebody can go on: the first writer, or all readers when no writer wants it. With the guard. The bits stay as long as they are true: a writer that has been
// woken and has not looked yet still keeps new readers out.
void wake_next(Rwlock& l) {
    if (wake_first(l.writers) || l.writers_waiting) return;
    l.state.fetch_and(~(kReadersWait | kWritersWait));
    wake_all(l.readers);
}
void free_again(Rwlock& l) { std::lock_guard lock(l.guard); wake_next(l); }

int32_t read_later(Pthread& t, Rwlock& l, int64_t deadline) {
    Waiter w(t);
    for (;;) {
        {
            std::lock_guard lock(l.guard);
            l.state.fetch_or(kReadersWait);                 // first the bit, then the look: who frees it after the look sees the bit and comes for the guard
            if (try_read(t, l)) {
                if (l.readers.empty()) l.state.fetch_and(~kReadersWait);
                return 0;
            }
            w.woken = false;
            l.readers.push(w);
        }
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) continue;
        const bool waited = LeaveQueue(l.guard, l.readers, w).now();
        if (how == Parked::TimedOut && waited) return kETIMEDOUT;       // a bit that nobody stands for any more costs one look at the empty queue
        if (how == Parked::Interrupted) checkpoint(t);      // when readers are woken all are: there is nobody to pass it on to
    }
}
int32_t write_later(Pthread& t, Rwlock& l, int64_t deadline) {
    struct Wanting {                                        // counted until it has the lock or does not want it any more
        Rwlock& l;
        bool has_it = false;
        explicit Wanting(Rwlock& lock) : l(lock) { std::lock_guard g(l.guard); ++l.writers_waiting; }
        ~Wanting() {
            std::lock_guard g(l.guard);
            if (--l.writers_waiting) { if (!has_it && !(l.state.load() & (kWriter | kReaders))) wake_next(l); return; }
            l.state.fetch_and(~kWritersWait);
            if (!has_it && !(l.state.load() & kWriter)) wake_next(l);        // the readers that it kept out
        }
    } wanting(l);
    Waiter w(t);
    for (;;) {
        {
            std::lock_guard lock(l.guard);
            l.state.fetch_or(kWritersWait);
            if (try_write(t, l)) { wanting.has_it = true; return 0; }
            w.woken = false;
            l.writers.push(w);
        }
        const Parked how = park(w, deadline);
        if (how == Parked::Woken) continue;
        const bool waited = LeaveQueue(l.guard, l.writers, w).now();
        if (how == Parked::TimedOut && waited) return kETIMEDOUT;
        if (how == Parked::Interrupted && t.attention.load(std::memory_order_relaxed)) {
            if (!waited) { std::lock_guard lock(l.guard); wake_first(l.writers); }          // it was woken for the lock, and may be away for long
            checkpoint(t);
        }
    }
}

int32_t unlock(Pthread& t, Rwlock& l) {
    uint32_t seen = l.state.load(std::memory_order_relaxed);
    if (seen & kWriter) {
        if (l.writer.load(std::memory_order_relaxed) != t.id) return kEPERM;
        l.writer.store(0, std::memory_order_relaxed);
        if (l.state.fetch_and(~kWriter, std::memory_order_acq_rel) & (kWritersWait | kReadersWait)) free_again(l);
        return 0;
    }
    do {
        if (!(seen & kReaders)) return kEPERM;
    } while (!l.state.compare_exchange_weak(seen, seen - 1, std::memory_order_acq_rel, std::memory_order_relaxed));
    if (t.read_locks) --t.read_locks;
    if ((seen & kReaders) == 1 && (seen & (kWritersWait | kReadersWait))) free_again(l);
    return 0;
}

template <class Deadline> int32_t lock(uint64_t* variable, bool write, const Deadline& deadline) {
    Rwlock* const l = lock_of(variable);
    if (!l) return kEINVAL;
    Pthread& t = self();
    checkpoint(t);
    const auto now = [&] { return write ? try_write(t, *l) : try_read(t, *l); };
    if (now()) return 0;
    int64_t until = 0;
    if (const int32_t error = deadline(until)) return error;            // a moment that is over or no moment at all matters only when it has to wait
    for (int i = 0; i < 100; ++i) { breathe(); if (now()) return 0; }
    return write ? write_later(t, *l, until) : read_later(t, *l, until);
}
const auto for_ever = [](int64_t& until) { until = kForever; return int32_t(0); };
const auto at_once = [](int64_t&) { return int32_t(kEBUSY); };
auto until_moment(const Timespec* moment) {
    return [moment](int64_t& until) -> int32_t {
        if (!valid(moment)) return kEINVAL;
        until = deadline_of(*moment);
        return 0;
    };
}
auto within(uint32_t microseconds) { return [microseconds](int64_t& until) { until = deadline_in(microseconds); return int32_t(0); }; }

}  // namespace

int32_t rwlock_init_named(uint64_t* variable, const uint64_t* attr, const char* name) {
    if (!variable || (attr && !attributes(attr))) return kEINVAL;
    Rwlock* const l = stable<Rwlock>().take();
    if (name) l->name = name;
    shared(variable).store(reinterpret_cast<uint64_t>(l), std::memory_order_release);
    return 0;
}
int32_t pthread_rwlock_init(uint64_t* variable, const uint64_t* attr) { return rwlock_init_named(variable, attr, nullptr); }
int32_t pthread_rwlock_destroy(uint64_t* variable) {
    if (!variable) return kEINVAL;
    const uint64_t v = shared(variable).load(std::memory_order_acquire);
    if (v == kLockDestroyed) return kEINVAL;
    if (!v) return 0;
    Rwlock& l = *object_at<Rwlock>(v);
    if (l.state.load(std::memory_order_acquire) & (kWriter | kReaders)) return kEBUSY;
    shared(variable).store(kLockDestroyed, std::memory_order_release);
    std::unique_lock guard(l.guard);
    const bool nobody = l.readers.empty() && !l.writers_waiting;
    guard.unlock();
    if (nobody) stable<Rwlock>().give(&l);
    return 0;
}

int32_t pthread_rwlock_rdlock(uint64_t* variable) { return lock(variable, false, for_ever); }
int32_t pthread_rwlock_tryrdlock(uint64_t* variable) { return lock(variable, false, at_once); }
int32_t pthread_rwlock_timedrdlock(uint64_t* variable, const Timespec* until) { return lock(variable, false, until_moment(until)); }
int32_t pthread_rwlock_reltimedrdlock_np(uint64_t* variable, uint32_t microseconds) { return lock(variable, false, within(microseconds)); }
int32_t pthread_rwlock_wrlock(uint64_t* variable) { return lock(variable, true, for_ever); }
int32_t pthread_rwlock_trywrlock(uint64_t* variable) { return lock(variable, true, at_once); }
int32_t pthread_rwlock_timedwrlock(uint64_t* variable, const Timespec* until) { return lock(variable, true, until_moment(until)); }
int32_t pthread_rwlock_reltimedwrlock_np(uint64_t* variable, uint32_t microseconds) { return lock(variable, true, within(microseconds)); }
int32_t pthread_rwlock_unlock(uint64_t* variable) {
    const uint64_t v = variable ? shared(variable).load(std::memory_order_acquire) : 0;
    if (v <= kLockDestroyed) return kEINVAL;                // nobody has ever locked it, or it is gone
    Pthread& t = self();
    const int32_t error = unlock(t, *object_at<Rwlock>(v));
    checkpoint(t);
    return error;
}
int32_t pthread_rwlock_setname_np(uint64_t* variable, const char* name) {
    Rwlock* const l = lock_of(variable);
    if (!l) return kEINVAL;
    std::lock_guard guard(l->guard);
    l->name = name ? name : "";
    return 0;
}

int32_t pthread_rwlockattr_init(uint64_t* attr) {
    if (!attr) return kEINVAL;
    *attr = reinterpret_cast<uint64_t>(stable<LockAttributes>().take());
    return 0;
}
int32_t pthread_rwlockattr_destroy(uint64_t* attr) {
    LockAttributes* const a = attributes(attr);
    if (!a) return kEINVAL;
    *attr = 0;
    stable<LockAttributes>().give(a);
    return 0;
}
int32_t pthread_rwlockattr_gettype_np(const uint64_t* attr, int32_t* type) {
    const LockAttributes* const a = attributes(attr);
    if (!a || !type) return kEINVAL;
    *type = a->type;
    return 0;
}
int32_t pthread_rwlockattr_settype_np(uint64_t* attr, int32_t type) {
    LockAttributes* const a = attributes(attr);
    if (!a || type < 0 || type > 2) return kEINVAL;
    a->type = type;
    return 0;
}
int32_t pthread_rwlockattr_getpshared(const uint64_t* attr, int32_t* shared) {
    if (!attributes(attr) || !shared) return kEINVAL;
    *shared = 0;
    return 0;
}
int32_t pthread_rwlockattr_setpshared(uint64_t* attr, int32_t shared) { return attributes(attr) && shared == 0 ? 0 : kEINVAL; }

}  // namespace nue::legacy::ps4::system::threads
