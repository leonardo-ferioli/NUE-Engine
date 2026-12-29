// Barriers: as many threads as the barrier counts wait for each other, and one of them is told that it was the last.
#include "threads/functions.hpp"
#include "threads/stable.hpp"
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include <atomic>

namespace nue::legacy::ps4::system::threads {
namespace {

struct BarrierAttributes { void renew() {} };
bool good(const uint64_t* attr) { return attr && *attr; }

struct Barrier {
    std::mutex guard;
    WaitQueue waiters;
    uint32_t wanted = 0, here = 0;
    std::string name;
    void renew() { here = 0; name.clear(); }
};
Barrier* barrier_of(uint64_t* variable) {
    return variable ? object_at<Barrier>(shared(variable).load(std::memory_order_acquire)) : nullptr;
}

}  // namespace

int32_t barrier_init_named(uint64_t* variable, const uint64_t*, uint32_t count, const char* name) {
    if (!variable || !count || count > 0x7FFFFFFF) return kEINVAL;
    Barrier* const b = stable<Barrier>().take();
    b->wanted = count;
    if (name) b->name = name;
    shared(variable).store(reinterpret_cast<uint64_t>(b), std::memory_order_release);
    return 0;
}
int32_t pthread_barrier_init(uint64_t* variable, const uint64_t* attr, uint32_t count) { return barrier_init_named(variable, attr, count, nullptr); }
int32_t pthread_barrier_destroy(uint64_t* variable) {
    Barrier* const b = barrier_of(variable);
    if (!b) return kEINVAL;
    {
        std::lock_guard lock(b->guard);
        if (b->here) return kEBUSY;
    }
    shared(variable).store(0, std::memory_order_release);
    stable<Barrier>().give(b);
    return 0;
}

int32_t pthread_barrier_wait(uint64_t* variable) {
    Barrier* const b = barrier_of(variable);
    if (!b) return kEINVAL;
    Pthread& t = self();
    checkpoint(t);
    Waiter w(t);
    {
        std::lock_guard lock(b->guard);
        if (b->here + 1 == b->wanted) {
            b->here = 0;                                    // the next round may begin before the others are awake
            wake_all(b->waiters);
            return -1;                                      // PTHREAD_BARRIER_SERIAL_THREAD
        }
        ++b->here;
        b->waiters.push(w);
    }
    struct Leave {                                          // only a handler that ends the thread takes it out before the others are here
        Barrier& b;
        Waiter& w;
        ~Leave() { std::lock_guard lock(b.guard); if (w.queued) { b.waiters.remove(w); --b.here; } }
    } leave{*b, w};
    while (park(w) != Parked::Woken) checkpoint(t);
    return 0;
}
int32_t pthread_barrier_setname_np(uint64_t* variable, const char* name) {
    Barrier* const b = barrier_of(variable);
    if (!b) return kEINVAL;
    std::lock_guard lock(b->guard);
    b->name = name ? name : "";
    return 0;
}

int32_t pthread_barrierattr_init(uint64_t* attr) {
    if (!attr) return kEINVAL;
    *attr = reinterpret_cast<uint64_t>(stable<BarrierAttributes>().take());
    return 0;
}
int32_t pthread_barrierattr_destroy(uint64_t* attr) {
    if (!good(attr)) return kEINVAL;
    stable<BarrierAttributes>().give(object_at<BarrierAttributes>(*attr));
    *attr = 0;
    return 0;
}
int32_t pthread_barrierattr_getpshared(const uint64_t* attr, int32_t* shared) {
    if (!good(attr) || !shared) return kEINVAL;
    *shared = 0;
    return 0;
}
int32_t pthread_barrierattr_setpshared(uint64_t* attr, int32_t shared) { return good(attr) && shared == 0 ? 0 : kEINVAL; }

}  // namespace nue::legacy::ps4::system::threads
