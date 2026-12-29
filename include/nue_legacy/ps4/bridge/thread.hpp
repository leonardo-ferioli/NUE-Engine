// Guest threads: a host thread with registers (X64Context), a guest stack and the control block that fs points to, with the thread-local storage of every image below
// it (TLS variant II, as FreeBSD on x86-64). pthreads are the system layer's (src/legacy/ps4/system/threads) and are built on this.
#pragma once
#include "nue_legacy/ps4/bridge/abi.hpp"

#include "nue/core.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace nue::legacy::ps4 {

// What fs:[0] leads to. Code reads `self`, the canary at fs:[0x28] and, through __tls_get_addr, `dtv`.
struct Tcb {
    Tcb* self;
    uint64_t* dtv;                       // [0] generation, [1] number of modules, [1 + module] the block of each
    void* thread;                        // the pthread object of the system layer
    void* spare[2];
    uint64_t canary;
    void* fiber;                         // the running sceFiber, null outside
    uint64_t reserved;
};
static_assert(sizeof(Tcb) == 0x40);

struct ThreadDesc {
    const char* name = "";
    uint64_t entry = 0, argument = 0;    // void* entry(void*)
    uint64_t stack_bytes = 64 << 10;
    void* stack = nullptr;               // memory of the title's own to use as the stack (its lowest address); null: taken from the window
    nue_thread_priority priority = NUE_THREAD_PRIORITY_NORMAL;
    uint64_t host_stack_bytes = 0;       // of the host thread, whose stack holds the C++ frames of the recompiled functions. 0: from stack_bytes
    void* owner = nullptr;               // Thread::owner from the start
};

class Thread {
public:
    X64Context* context = nullptr;       // the registers now running: the thread's own, or those of its present fiber
    Tcb* tcb = nullptr;
    uint64_t stack_low = 0, stack_high = 0;
    uint32_t id = 0;                     // from 1; the first is the main thread of the title
    char name[32] = {};
    void* owner = nullptr;               // the system layer's object
    nue_thread host = 0;                 // 0: a host thread that attached itself
    struct Impl;
    std::unique_ptr<Impl> impl;
    Thread();
    ~Thread();
};

X64Context& current();                   // the guest's registers of the thread that is running. A host thread that never ran guest code is attached: it gets a stack and a block
                                        // of its own. Its floating-point mode stays the host's: x64::apply_mxcsr if the guest code it calls depends on it
Thread& current_thread();
Thread* current_thread_or_null();

// Starts a thread. `ready` runs on the caller's thread before the new one does anything, with the Thread complete: the place to note its id and its host handle.
// `ended` runs on the new thread after its guest code (the entry returned, or exit_thread), with the value; the Thread is destroyed when `ended` returns, so whoever
// kept something of it lets go there. Both may be null. False: no memory.
bool start_thread(const ThreadDesc& desc, void (*ready)(Thread& thread), void (*ended)(Thread& thread, uint64_t value));
[[noreturn]] void exit_thread(uint64_t value);          // from any depth: a C++ exception (ThreadExit) through the frames of guest and host functions
struct ThreadExit { uint64_t value; };
// The host's nearest to a priority of the console, where 256 goes first, 700 is the usual one and 767 goes last.
nue_thread_priority host_priority(int32_t console_priority);

// ---- thread-local storage of the images
// Gives an image its module number (from 1, in the order of the calls) and its place below the thread pointer. Threads that are running get their copy at once.
uint32_t add_tls_image(const void* initialised, uint64_t file_bytes, uint64_t memory_bytes, uint64_t alignment);
// The same in two steps, for images that are linked together: a relocation needs the number and the place, and what a thread starts with is right only when they are done.
uint32_t reserve_tls_image(uint64_t memory_bytes, uint64_t alignment);
void fill_tls_image(uint32_t module, const void* initialised, uint64_t file_bytes);       // `initialised` is kept, not copied. Again: running threads get a fresh copy
inline constexpr uint64_t kMaxTlsAlignment = 4096;
uint64_t tls_offset(uint32_t module);                   // distance of the block below the thread pointer: what R_X86_64_TPOFF64 subtracts. 0: no such module
void* tls_address(uint32_t module, uint64_t offset);    // __tls_get_addr for the running thread

}  // namespace nue::legacy::ps4
