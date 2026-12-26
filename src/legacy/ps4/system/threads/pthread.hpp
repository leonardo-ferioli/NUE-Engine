// A thread as the system layer's parts share it. The object is what the title holds as ScePthread: an opaque pointer. threads/ owns it; sync/, files/, process/ and fiber/
// read it. Package ps4-kernel-threads.
#pragma once
#include "nue_legacy/ps4/bridge/thread.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace nue::legacy::ps4::system {

inline constexpr int32_t kPriorityHighest = 256, kPriorityDefault = 700, kPriorityLowest = 767;      // smaller numbers go first
enum SchedulingPolicy : int32_t { kFifo = 1, kOther = 2, kRoundRobin = 3 };

struct Pthread {
    uint32_t id = 0;                     // what scePthreadGetthreadid answers
    std::string name;
    uint64_t entry = 0, argument = 0;
    int32_t priority = kPriorityDefault, policy = kFifo;
    uint64_t affinity = 0x7F;            // cores the title lets it use: bits 0 to 6
    uint64_t stack_low = 0, stack_bytes = 0, guard_bytes = kDefaultGuard;
    bool detached = false;

    std::mutex mutex;                    // for the four below
    std::condition_variable ended;
    bool finished = false;
    uint64_t result = 0;
    Thread* thread = nullptr;            // the bridge's; null once it has ended
    std::atomic<uint32_t> references{1}; // the running thread has one, each join or lookup in progress another

    std::vector<uint64_t> specific;      // thread-specific data by key (touched by its own thread only)
    std::vector<std::pair<uint64_t, uint64_t>> cleanup;                  // pthread_cleanup_push: function, argument
    std::atomic<uint32_t> pending_signal{0};                             // sceKernelRaiseException for it: taken at its next call of the system (checkpoint)

    static constexpr uint64_t kDefaultGuard = 0x4000, kDefaultStack = 64 << 10;
};

Pthread& self();                         // of the running thread; a host thread that calls in gets one
Pthread* from_handle(uint64_t handle);   // null: not a thread that exists
// Runs what another thread asked of this one (exception handlers of garbage collectors). Every function of the layer that waits calls it before and after waiting, and
// waits in slices or on something that the asking thread wakes.
void checkpoint(Pthread& thread);
void interrupt(Pthread& thread);         // the asking side: sets the thread's condition so that a wait inside the layer comes back to checkpoint

}  // namespace nue::legacy::ps4::system
