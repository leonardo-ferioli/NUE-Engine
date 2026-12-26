// Guest threads. Each is a thread of the host with a context and a stack of the guest, and it runs guest code only while it holds one of the console's three cores:
// games rely on two threads of one core never running at the same time. Who gets a core is decided here, by the console's rules: the highest priority that is ready,
// no change between equal ones until the running one yields or waits, and at once when a better one becomes ready (taken at the next function entry or system call).
//
// The kernel objects (mutexes, events, queues) are the system module's. They are built from lock(), sleep() and wake().
#pragma once
#include "nue_legacy/ppc/context.h"

#include <cstdint>
#include <functional>
#include <memory>

namespace nue::legacy::wiiu {

struct GuestThread {
    ppc::PPCContext750* context = nullptr;
    uint32_t object = 0;                                         // the guest's OSThread
    uint32_t affinity = 7;                                       // bits 0-2
    int32_t priority = 16;                                       // 0 highest, 31 lowest
    int32_t core = -1;                                           // it runs there now
    void* kernel = nullptr;                                      // the system module's own
};
struct WaitQueue { GuestThread* first = nullptr; };              // threads that sleep, in the order they came: the system decides whom it wakes

class Cores {
public:
    virtual ~Cores() = default;
    virtual GuestThread* create(uint32_t object, uint32_t stack_top, int32_t priority, uint32_t affinity) = 0;       // does not run
    virtual void start(GuestThread& t, std::function<void(ppc::PPCContext750& ctx)> run) = 0;                        // makes it ready
    virtual void destroy(GuestThread& t) = 0;                    // one that has ended
    virtual GuestThread* current() = 0;                          // null on a thread that is none of the guest's
    virtual int32_t current_core() = 0;

    // The kernel's one lock. Guest threads and the layer's own threads take it around every change of a kernel object.
    virtual void lock() = 0;
    virtual void unlock() = 0;
    // With the lock held, on a guest thread: gives up the core and sleeps until wake(). It has the lock and a core again when it returns. false: `timeout` (ticks of
    // the time base, 0: none) went by.
    virtual bool sleep(WaitQueue& queue, uint64_t timeout_ticks) = 0;
    virtual void wake(GuestThread& t) = 0;                       // with the lock held: takes it out of its queue and makes it ready
    virtual void set_priority(GuestThread& t, int32_t priority) = 0;                         // with the lock held
    virtual void set_affinity(GuestThread& t, uint32_t affinity) = 0;
    virtual void yield() = 0;                                    // lets an equal one run
    // Calls guest code as the console does from an interrupt: on a thread of the layer, on the core `core` ahead of everything, not while that core has interrupts off.
    virtual void interrupt(uint32_t core, std::function<void(ppc::PPCContext750& ctx)> run) = 0;
    virtual uint32_t disable_interrupts() = 0;                   // on the running core; what it returns goes to restore_interrupts
    virtual uint32_t restore_interrupts(uint32_t enabled) = 0;
    // A host function that takes long (a file, a wait for the picture) lets others use the core meanwhile.
    virtual void leave() = 0;
    virtual void enter() = 0;
};
struct OutsideCore {                                             // leave() and enter() around a block
    explicit OutsideCore(Cores& c) : cores(c) { cores.leave(); }
    ~OutsideCore() { cores.enter(); }
    Cores& cores;
};

}  // namespace nue::legacy::wiiu
