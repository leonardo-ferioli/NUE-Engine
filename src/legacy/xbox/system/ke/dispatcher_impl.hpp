// What the dispatcher keeps on the host, for the files that make it up: waits.cpp, objects.cpp, timers.cpp, apcs.cpp, queues.cpp.
#pragma once
#include "ke/ke.hpp"

#include <deque>
#include <optional>
#include <unordered_map>
#include <vector>

namespace nue::legacy::xbox::system {

struct Dispatcher::Impl {
    // One thread's wait, on its host stack.
    struct Waiter {
        enum class State : uint8_t { Waiting, Over, Again };        // Again: something came in between, and it has to begin anew
        Thread& thread;
        std::span<const uint32_t> objects;
        bool all, alertable, user, queue;                           // queue: KeRemoveQueue, whose result is an entry
        int64_t date;                                               // an absolute timeout, 0: it has none
        uint64_t event = 0;                                         // of the processor, for the time it ends
        State state = State::Waiting;
        uint32_t result = 0;
    };
    struct Timer {
        uint64_t event = 0;
        uint64_t when = 0;                                          // on the clock
        int64_t date = 0;                                           // of an absolute one that was not due yet
    };
    struct Due { Waiter* waiter; uint32_t timer; };                 // one of them

    explicit Impl(Kernel& kernel);
    ~Impl();

    KThread& block_of(const Thread& t) { return *k.ptr<KThread>(t.kthread); }

    // ---- waits.cpp
    bool ready(uint32_t object, uint32_t kthread);
    bool take(uint32_t object, uint32_t kthread);                   // true: a mutant whose owner ended
    std::optional<uint32_t> try_now(std::span<const uint32_t> objects, bool all, uint32_t kthread);
    void sleep(Waiter& w, uint64_t until);                          // until its state changes
    void end(Waiter& w, Waiter::State state, uint32_t result, int32_t boost = 0);
    void forget(Waiter& w);
    Waiter* waiter_of(const Thread& t);
    bool begin(Thread& t);                                          // a wait. True: the one that KeSetEvent(..., Wait) announced, and somebody may be ready since then
    NtStatus wait(Waiter& w, const int64_t* timeout);
    NtStatus look_for_alert(const Thread& t, bool alertable, bool user);     // kStatusSuccess: nothing

    // ---- timers.cpp
    void arm(uint32_t address, Timer& t);
    void ring(Due due);
    void timer_is_due(uint32_t address);

    // ---- apcs.cpp
    uint32_t next_kernel_apc(const Thread& t);                      // that may run now, 0: none
    void run_apc(Thread& t, uint32_t apc);
    void run_user_apcs(Thread& t);
    void end_apcs(Thread& t);

    // ---- queues.cpp
    void give_entries(uint32_t queue);
    void leave_queue(uint32_t queue);                               // one of its threads waits for something else, or left it
    void detach_queue(Thread& t);

    // ---- objects.cpp
    void link_mutant(uint32_t mutant, uint32_t kthread);
    void unlink_mutant(uint32_t mutant);

    Kernel& k;
    std::unordered_map<uint32_t, std::vector<Waiter*>> waiting;     // by object, in the order they came
    std::vector<Waiter*> all_waiters;
    std::unordered_map<uint32_t, Timer> timers;                     // those that run, by address
    std::deque<Due> due;                                            // time is up, and the DPC below was not there yet
    uint32_t clock_dpc = 0;
    uint32_t apc_free = 0, apc_drop = 0;                            // KernelRoutine and RundownRoutine of the APCs that queue_apc makes
};

}  // namespace nue::legacy::xbox::system
