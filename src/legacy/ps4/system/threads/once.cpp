// pthread_once: the state is in the title's own memory, and who waits for the one thread that runs the function waits in a table by the address of it.
#include "threads/functions.hpp"
#include "threads/wait_queue.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

#include <array>
#include <atomic>

namespace nue::legacy::ps4::system::threads {
namespace {

enum : int32_t { kNever = 0, kDone = 1, kRunning = 2, kRunningAndAwaited = 3 };

struct Bucket { std::mutex guard; WaitQueue waiters; };
Bucket& bucket_of(const void* address) {
    static auto* table = new std::array<Bucket, 64>;
    return (*table)[(reinterpret_cast<uintptr_t>(address) >> 4) % table->size()];
}
std::atomic<int32_t>& state_of(GuestOnce* once) { return *reinterpret_cast<std::atomic<int32_t>*>(&once->state); }

// Whoever runs the function says how it went, also when the thread ends inside it: then the next one runs it.
struct Running {
    GuestOnce* once;
    int32_t outcome = kNever;
    ~Running() {
        if (state_of(once).exchange(outcome) != kRunningAndAwaited) return;
        Bucket& b = bucket_of(once);
        std::lock_guard lock(b.guard);
        wake_all(b.waiters);                                // those of another address with the same place look again and go back to sleep
    }
};

}  // namespace

int32_t pthread_once(X64Context& c, GuestOnce* once, uint64_t routine) {
    if (!once || !routine) return kEINVAL;
    std::atomic<int32_t>& state = state_of(once);
    for (;;) {
        int32_t seen = state.load(std::memory_order_acquire);
        if (seen == kDone) return 0;
        if (seen == kNever) {
            if (!state.compare_exchange_strong(seen, kRunning)) continue;
            Running running{once};
            call_guest(c, routine);
            running.outcome = kDone;
            return 0;
        }
        if (seen == kRunning && !state.compare_exchange_strong(seen, kRunningAndAwaited)) continue;
        if (seen != kRunning && seen != kRunningAndAwaited) return kEINVAL;
        Pthread& t = self();
        Waiter w(t);
        Bucket& b = bucket_of(once);
        {
            std::lock_guard lock(b.guard);
            if (state.load() != kRunningAndAwaited) continue;
            b.waiters.push(w);
        }
        LeaveQueue leave_queue(b.guard, b.waiters, w);
        while (park(w) != Parked::Woken) checkpoint(t);
    }
}

// Nothing forks here: the console's titles cannot either.
int32_t pthread_atfork(uint64_t, uint64_t, uint64_t) { return 0; }

}  // namespace nue::legacy::ps4::system::threads
