// The console's one processor. Guest threads take turns on one host thread, each on a stack of its own (x86/fiber.hpp); the highest priority that is ready runs. So
// what the console's code takes for granted holds: raising the IRQL keeps every other thread out, a read-modify-write is not interrupted, and memory has one order.
//
// Things from outside (interrupt lines, times, posted functions) come in at "safe points": backward branches of the guest, enabling interrupts, lowering the IRQL,
// blocking. There the interrupt routines and DPCs of the game run, on the interrupted thread's context, which is put back afterwards.
//
// Everything here is for the processor's thread unless a comment says "any thread".
#pragma once
#include "nue_legacy/x86/fiber.hpp"
#include "nue_legacy/x86/host_call.hpp"
#include "nue_legacy/xbox/clock.hpp"
#include "nue_legacy/xbox/device.hpp"
#include "nue_legacy/xbox/kernel_types.hpp"

#include <atomic>
#include <deque>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace nue::legacy::xbox {

class Bridge;
class Processor;

enum : uint8_t { kPassiveLevel = 0, kApcLevel = 1, kDispatchLevel = 2, kHighLevel = 31 };

// Thrown through the guest's frames to end a thread (PsTerminateSystemThread). Host functions let it pass.
struct ThreadExit { NtStatus status; };

struct ThreadDesc {
    uint32_t stack_bytes = 0;                           // of the guest; rounded up, 64 KiB at least
    uint32_t tls_bytes = 0;
    uint32_t extension_bytes = 0;                       // after the ETHREAD, for who creates the thread
    uint32_t system_routine = 0;                        // called with (start_routine, start_context); 0: start_routine(start_context)
    uint32_t start_routine = 0, start_context = 0;
    int priority = 8;
    bool suspended = false;
};

class Thread {
public:
    enum class State : uint8_t { Ready, Running, Waiting, Suspended, Ended };
    Thread() { ctx.setjmps = nullptr; }                  // the rest by Processor::create
    x86::X86Context ctx;
    uint32_t kthread = 0;                               // guest address of its EThread, which begins with the KThread
    uint32_t kpcr = 0;                                  // ctx.fs_base
    uint32_t id = 0;
    uint32_t stack = 0, stack_bytes = 0;                // of the guest
    int priority = 8;
    State state = State::Suspended;
    NtStatus exit_status = 0;
    void* waiting = nullptr;                            // for who blocked it: what it waits for

private:
    friend class Processor;
    ThreadDesc start;
    x86::HostFiber* fiber = nullptr;
    uint32_t wake_value = 0;
    bool ending = false, released = false;
    uint32_t suspended = 0;
};

class Processor {
public:
    static constexpr uint32_t kWakeTimeout = 0xFFFFFFFF;

    Processor(Bridge& bridge, Clock& clock);
    ~Processor();

    // ---- threads
    Thread* create(const ThreadDesc& desc);             // null: no memory. It runs when the processor gets to it
    Thread& current();                                  // in an interrupt routine: the interrupted one. While nothing runs: the idle thread
    Thread* find(uint32_t kthread);                     // by guest address
    void set_priority(Thread& t, int priority);         // 0 to 31. May switch
    uint32_t suspend(Thread& t);                        // the count before
    uint32_t resume(Thread& t);
    [[noreturn]] void exit(NtStatus status) { throw ThreadExit{status}; }
    // Waits until wake() or the time; the value given to wake(), or kWakeTimeout. IRQL below 2 only.
    uint32_t block(uint64_t until = kForever);
    void wake(Thread& t, uint32_t value);               // a thread that is not waiting is left alone. Never switches by itself: reschedule() does
    void reschedule();                                  // a thread of higher priority that is ready gets the processor now, if the IRQL allows
    void yield();                                       // also one of the same priority
    std::function<void(Thread&)> on_end;                // the thread's code is over; its guest memory is still there. The kernel signals and frees it
    void release(Thread& t);                            // forgets an ended thread and frees its guest memory

    // ---- interrupt request level: the byte the guest reads at fs:[24h]
    uint8_t irql();
    uint8_t raise_irql(uint8_t level);                  // the level before
    void lower_irql(uint8_t level);                     // what was held back runs before it returns

    // ---- interrupts and DPCs
    void connect(uint32_t line, uint32_t kinterrupt);   // guest address of the game's KInterrupt, which has the routine
    void disconnect(uint32_t line);
    void set_line(uint32_t line, bool asserted);        // any thread
    bool queue_dpc(uint32_t kdpc, uint32_t argument1, uint32_t argument2);      // false: already there
    bool remove_dpc(uint32_t kdpc);
    bool in_interrupt() const { return interrupts_ != 0; }

    // ---- time
    uint64_t now() { return clock_.now(); }                                      // any thread
    uint64_t at(uint64_t time, std::function<void()> f);                         // any thread. A number for cancel(), never 0
    void cancel(uint64_t number);                                                // any thread. One that is running now goes on
    void post(std::function<void()> f) { at(0, std::move(f)); }                  // any thread

    // ---- running
    int run();                                          // makes the calling thread the processor until stop(). The guest's faults come out as exceptions
    void stop(int code);                                // any thread. On the processor, call end_run() to leave the guest
    [[noreturn]] void end_run(int code);
    void safe_point(x86::X86Context& ctx);              // Machine::safepoint

private:
    struct Later { uint64_t number; std::function<void()> f; };
    struct EndOfRun {};
    void main_loop();
    void unwind_threads();
    void deliver();                                     // whatever may come in now, all of it
    bool deliver_one();
    void run_later();
    void call_in_interrupt(uint8_t level, bool dpc, uint32_t routine, std::initializer_list<uint32_t> arguments);
    Thread* take_ready();
    int highest_ready() const;                          // -1: none
    void put_ready(Thread& t, bool front);
    void leave(Thread& t);                              // from the thread's stack to the main loop's, until it runs again
    void run_thread(Thread& t);
    static void thread_entry(void* thread);
    bool build(Thread& t);
    void free_guest_memory(Thread& t);
    void set_active(Thread& t);
    void attention();                                   // any thread
    void ticker();
    Kpcr& block_of(Thread& t);

    Bridge& bridge_;
    Clock& clock_;
    std::vector<std::unique_ptr<Thread>> threads_;
    std::deque<Thread*> ready_[32];
    Thread idle_;
    Thread* current_ = &idle_;
    x86::HostFiber* main_ = nullptr;
    uint32_t next_id_ = 4;
    uint32_t interrupts_ = 0, interrupt_stack_ = 0;     // how many routines are nested; the guest stack they run on
    uint32_t connected_[32] = {};
    std::deque<uint32_t> dpcs_;
    bool in_later_ = false;

    std::mutex mutex_;                                  // of later_, next_number_ and running_
    std::condition_variable changed_;
    std::multimap<uint64_t, Later> later_;              // by time
    uint64_t next_number_ = 1;
    bool running_ = false;
    std::atomic<uint64_t> next_time_{kForever}, slice_end_{kForever};
    std::atomic<uint32_t> lines_{0};
    std::atomic<bool> attention_{false}, stopping_{false};
    std::atomic<x86::X86Context*> active_{nullptr};
    std::atomic<int> exit_code_{0};
    std::exception_ptr fault_;
};

}  // namespace nue::legacy::xbox
