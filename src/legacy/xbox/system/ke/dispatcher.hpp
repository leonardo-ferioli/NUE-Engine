// Waiting, for everything that begins with a DISPATCHER_HEADER: events, mutants, semaphores, timers, queues, threads. The game initialises many of them in its own
// memory (KeInitializeEvent) and may read SignalState itself, so the state is in the guest's header and nowhere else; who waits is kept here, by the address of the
// object. All of it runs on the processor's thread, so nothing needs a lock.
//
// Who changes a state gives the object to the first thread that can go on with it, at once and in that thread's name: when the thread runs again its wait is over already.
// So no wait can end twice, and nothing that a thread was given can be taken by another one in between.
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

#include <cstdint>
#include <memory>
#include <span>

namespace nue::legacy::xbox { class Thread; }

namespace nue::legacy::xbox::system {

class Kernel;

// KPROCESSOR_MODE of a wait. Titles run in the kernel's mode all the time; what is left of the difference is that a wait of the user's mode takes user APCs.
enum class WaitMode : uint8_t { Kernel = 0, User = 1, ByAlertable = 2 };        // ByAlertable: User when the wait is alertable, else Kernel

class Dispatcher {
public:
    explicit Dispatcher(Kernel& kernel);
    ~Dispatcher();

    // KeWaitForSingleObject and its family, on dispatcher headers (Objects::waitable gives the one of an object; 0 is always there). `timeout` as the kernel takes it: null for
    // ever, negative relative and positive absolute, in 100 ns.
    // kStatusSuccess + index, kStatusAbandonedWait + index, kStatusTimeout, and with `alertable` kStatusUserApc (its routines ran) and kStatusAlerted.
    NtStatus wait(std::span<const uint32_t> objects, bool all, bool alertable, const int64_t* timeout, WaitMode mode = WaitMode::ByAlertable);
    NtStatus wait(uint32_t object, bool alertable = false, const int64_t* timeout = nullptr, WaitMode mode = WaitMode::ByAlertable) { return wait({&object, 1}, false, alertable, timeout, mode); }
    NtStatus delay(bool alertable, const int64_t* timeout, WaitMode mode = WaitMode::ByAlertable);      // KeDelayExecutionThread. No time at all: yields

    // The state of an object went up: threads that can go on now do. Whoever changes SignalState calls this, and Processor::reschedule() when it is done. `boost` is what
    // the thread gets with Processor::boosts.
    void signaled(uint32_t object, int32_t boost = 0);
    // Events. The state before.
    int32_t set_event(uint32_t event, int32_t boost = 0);
    int32_t reset_event(uint32_t event);
    int32_t pulse_event(uint32_t event, int32_t boost = 0);         // only who waits already goes on
    uint32_t set_event_for_first(uint32_t event);                   // the KThread of who waited first and has it now; 0: nobody waited, and the event is set
    // Mutants and semaphores: exceptions of the kernel come back as a status.
    NtStatus release_mutant(uint32_t mutant, bool abandoned, int32_t* previous = nullptr);
    void own_mutant(uint32_t mutant);                               // a new one, by the current thread
    NtStatus release_semaphore(uint32_t semaphore, int32_t count, int32_t* previous = nullptr, int32_t boost = 0);

    // Timers. `due` as a timeout; period in milliseconds, 0 for once; `dpc` is queued each time it is due, 0 for none. True: it was running.
    bool set_timer(uint32_t timer, int64_t due, int32_t period_ms, uint32_t dpc);
    bool cancel_timer(uint32_t timer);
    void expire();                                                  // the DPC of the clock: what is due happens
    void date_changed();                                            // NtSetSystemTime: absolute times are somewhere else now

    // Asynchronous procedure calls. A user one runs routine(context, argument1, argument2) when its thread waits alertably. False: the thread ends, or there is no memory.
    bool queue_apc(Thread& thread, uint32_t routine, uint32_t context, uint32_t argument1, uint32_t argument2);
    bool insert_apc(uint32_t kapc, uint32_t argument1, uint32_t argument2, int32_t boost = 0);      // a KApc of whoever owns its memory. False also: it is queued already
    bool remove_apc(uint32_t kapc);
    bool run_apcs();                                                // the user ones of the current thread. False: there was none
    void run_kernel_apcs();                                         // of the current thread, those that may run now
    bool alert(Thread& thread, WaitMode mode = WaitMode::Kernel);   // true: it was alerted already
    bool test_alert(WaitMode mode);
    void wait_again(Thread& thread);                                // it leaves the waits it is in and begins them anew when it runs: a suspended thread takes nothing

    // Queues (KQUEUE): entries for a number of threads that work at the same time. The state before.
    int32_t insert_queue(uint32_t queue, uint32_t entry, bool at_head);
    uint32_t remove_queue(uint32_t queue, const int64_t* timeout, WaitMode mode);   // a LIST_ENTRY, or kStatusTimeout or kStatusUserApc
    uint32_t end_queue(uint32_t queue);                             // the first of the entries that are left, 0: none

    // Completion ports. The object is a KQueue; a packet lies in it until NtRemoveIoCompletion takes it. io/ calls this when a request on a file that has a port is done.
    // False: no memory.
    bool post_completion(uint32_t port, uint32_t key, uint32_t apc_context, NtStatus status, uint32_t information);

    void thread_ended(Thread& thread);                              // of the current thread, by itself: its APCs go, its mutants are abandoned, and it is signaled
    uint64_t deadline(const int64_t* timeout) const;                // in the clock's nanoseconds; kForever for null

private:
    struct Impl;
    Kernel& kernel_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::xbox::system
