// Waiting, for everything that begins with a DISPATCHER_HEADER: events, mutants, semaphores, timers, queues, threads. The game initialises many of them in its own
// memory (KeInitializeEvent) and may read SignalState itself, so the state is in the guest's header and nowhere else; who waits is kept here, by the address of the
// object. All of it runs on the processor's thread, so nothing needs a lock.
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

#include <cstdint>
#include <memory>
#include <span>

namespace nue::legacy::xbox { class Thread; }

namespace nue::legacy::xbox::system {

class Kernel;

class Dispatcher {
public:
    explicit Dispatcher(Kernel& kernel);
    ~Dispatcher();

    // KeWaitForSingleObject and its family, on dispatcher headers (Objects::waitable gives the one of an object). `timeout` as the kernel takes it: null for ever, negative
    // relative and positive absolute, in 100 ns.
    // kStatusSuccess + index, kStatusAbandonedWait + index, kStatusTimeout, and with `alertable` kStatusUserApc (its routines ran) and kStatusAlerted.
    NtStatus wait(std::span<const uint32_t> objects, bool all, bool alertable, const int64_t* timeout);
    NtStatus wait(uint32_t object, bool alertable = false, const int64_t* timeout = nullptr) { return wait({&object, 1}, false, alertable, timeout); }
    NtStatus delay(bool alertable, const int64_t* timeout);         // KeDelayExecutionThread

    // The state of an object went up: threads that can go on now do. Whoever changes SignalState calls this, and Processor::reschedule() when it is done.
    void signaled(uint32_t object);
    // Events. The state before.
    int32_t set_event(uint32_t event);
    int32_t reset_event(uint32_t event);
    int32_t pulse_event(uint32_t event);                            // only who waits already goes on
    // Mutants and semaphores: exceptions of the kernel come back as a status.
    NtStatus release_mutant(uint32_t mutant, bool abandoned, int32_t* previous = nullptr);
    NtStatus release_semaphore(uint32_t semaphore, int32_t count, int32_t* previous = nullptr);
    // Timers. `due` as a timeout; period in milliseconds, 0 for once; `dpc` is queued each time it is due, 0 for none. True: it was running.
    bool set_timer(uint32_t timer, int64_t due, int32_t period_ms, uint32_t dpc);
    bool cancel_timer(uint32_t timer);

    // Asynchronous procedure calls. A user one runs routine(context, argument1, argument2) when its thread waits alertably.
    void queue_apc(Thread& thread, uint32_t routine, uint32_t context, uint32_t argument1, uint32_t argument2);
    bool run_apcs();                                                // of the current thread
    void alert(Thread& thread);

    // Completion ports. The object is a KQueue; a packet lies in it until NtRemoveIoCompletion takes it. io/ calls this when a request on a file that has a port is done.
    void post_completion(uint32_t port, uint32_t key, uint32_t apc_context, NtStatus status, uint32_t information);

    void thread_ended(Thread& thread);                              // signals it, and abandons its mutants
    uint64_t deadline(const int64_t* timeout) const;                // in the clock's nanoseconds; kForever for null

private:
    struct Impl;
    Kernel& kernel_;
    std::unique_ptr<Impl> impl_;
};

}  // namespace nue::legacy::xbox::system
