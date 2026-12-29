// A thread as the system layer's parts share it. The object is what the title holds as ScePthread: an opaque pointer. threads/ owns it; sync/, files/, process/
// and fiber/ read it. Package ps4-kernel-threads.
//
//   Pthread& t = self();
//   checkpoint(t);                 what others asked of this thread, first: a function that takes long or waits begins like this
//   ... a Waiter in a queue, park(), wake()                                    wait_queue.hpp
//   cancellation_point(t);         in the functions where POSIX lets pthread_cancel end a thread: sleeping, reading, sem_wait ...
#pragma once
#include "threads/alarm.hpp"

#include "nue_legacy/ps4/bridge/thread.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace nue::legacy::ps4::system {

inline constexpr int32_t kPriorityHighest = 256, kPriorityDefault = 700, kPriorityLowest = 767;      // smaller numbers go first
enum SchedulingPolicy : int32_t { kFifo = 1, kOther = 2, kRoundRobin = 3 };

struct Waiter;

struct Pthread {
    uint32_t id = 0;                     // what scePthreadGetthreadid answers. No two threads of a process ever have the same
    uint32_t id_upper = 0;               // always 0: titles read the number through the handle, as the 64 bits that the console has there
    std::string name;
    uint64_t entry = 0, argument = 0;
    int32_t priority = kPriorityDefault, policy = kFifo;
    uint64_t affinity = 0x7F;            // cores the title lets it use: bits 0 to 6
    uint64_t stack_low = 0, stack_bytes = 0, guard_bytes = kDefaultGuard;
    bool detached = false;               // or joined already: nobody may join it any more

    std::mutex mutex;                    // for the five below, and for name, priority, policy, affinity and detached
    std::condition_variable ended;
    std::atomic<bool> finished{false};
    uint64_t result = 0;
    Thread* thread = nullptr;            // the bridge's; null once it has ended
    Waiter* joiner = nullptr;            // who waits for its end
    std::atomic<uint32_t> references{1}; // the running thread has one, the title's handle another until it is joined or detached, a join in progress one more

    std::vector<uint64_t> specific;      // thread-specific data by key (touched by its own thread only) ...
    std::vector<uint32_t> specific_sequence;                             // ... and which key of that number it belongs to: numbers are used again
    std::vector<std::pair<uint64_t, uint64_t>> cleanup;                  // pthread_cleanup_push: function, argument
    std::atomic<uint32_t> pending_signal{0};                             // sceKernelRaiseException for it: taken at its next call of the system (checkpoint)

    std::atomic<uint32_t> attention{0};  // somebody has asked something of it: checkpoint looks closer
    std::atomic<bool> cancel_pending{false};
    bool cancel_enabled = true, cancel_asynchronous = false, exiting = false;                          // its own thread only
    uint32_t read_locks = 0;             // reader-writer locks it holds for reading (its own thread only)
    int32_t scope = 2, inherit = 4;      // attributes that are only told back
    bool titles_stack = false;           // the memory of its stack is the title's own
    bool started_here = false;           // by pthread_create: the bridge says when it ends

    std::mutex parking;                  // for the four below
    Alarm unpark;
    bool interrupted = false;            // interrupt() was called and no wait has noticed yet
    bool suspended = false, asleep = false;

    static constexpr uint64_t kDefaultGuard = 0x4000, kDefaultStack = 64 << 10;
    uint64_t handle() const { return reinterpret_cast<uint64_t>(this); }
};

// The memory of a Pthread stays one for as long as the process runs, and is used again long after its thread is gone: a pointer from either of these may be
// used without a lock.
Pthread& self();                         // of the running thread; a host thread that calls in gets one
Pthread* from_handle(uint64_t handle);   // null: not a thread that exists

// Runs what another thread asked of this one (exception handlers of garbage collectors, a suspension). Every function of the layer that waits calls it before
// and after waiting, and waits with park() or in slices. It may not return: a handler may end the thread, which is a C++ exception (ThreadExit). Hold no lock.
void attend(Pthread& thread);
inline void checkpoint(Pthread& thread) { if (thread.attention.load(std::memory_order_relaxed)) attend(thread); }
void interrupt(Pthread& thread);         // the asking side: a wait inside the layer comes back to checkpoint, and so does the next call of the system

// The thread ends here if pthread_cancel was called for it and it has not forbidden it. Does checkpoint too. Hold no lock.
void cancellation_point(Pthread& thread);

// Who runs `pending_signal` when its thread comes to a checkpoint (exceptions/). Called on that thread, with nothing locked; it may call the guest.
void set_signal_delivery(void (*deliver)(Pthread& thread, uint32_t signal));

}  // namespace nue::legacy::ps4::system
