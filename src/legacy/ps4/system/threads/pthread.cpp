// Who the running thread is, which threads exist, and what they ask of each other (pthread.hpp).
#include "threads/life.hpp"
#include "threads/stable.hpp"
#include "threads/wait_queue.hpp"

#include "memory/memory.hpp"
#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/process.hpp"

#include "nue/core.h"

#include <unordered_set>

namespace nue::legacy::ps4::system {
namespace threads {

struct PthreadMemory : Pthread {
    void renew() {
        id = 0;
        name.clear();
        entry = argument = 0;
        priority = kPriorityDefault;
        policy = kFifo;
        affinity = 0x7F;
        stack_low = stack_bytes = 0;
        guard_bytes = kDefaultGuard;
        detached = false;
        finished = false;
        result = 0;
        thread = nullptr;
        joiner = nullptr;
        references = 1;
        specific.clear();
        specific_sequence.clear();
        cleanup.clear();
        pending_signal = 0;
        attention = 0;
        cancel_pending = false;
        cancel_enabled = true;
        cancel_asynchronous = exiting = false;
        read_locks = 0;
        scope = 2;
        inherit = 4;
        titles_stack = started_here = false;
        std::lock_guard lock(parking);
        interrupted = suspended = asleep = false;
    }
};

namespace {

struct Registry {
    std::mutex mutex;
    std::unordered_set<Pthread*> known;
};
Registry& registry() { static auto* r = new Registry; return *r; }

std::atomic<void (*)(Pthread&, uint32_t)> g_deliver{nullptr};
std::atomic<uint32_t> g_main{0};                           // the number of the title's first thread, once it has called something of this folder

// Threads that this folder did not start: the title's main thread, threads of the host that call in, those that another part of the layer starts. Their object
// goes when the host's thread does.
struct Attached {
    Pthread* pthread = nullptr;
    ~Attached() { if (pthread) has_ended(*pthread, 0); }
};
#if defined(__clang__) || defined(__GNUC__)
__attribute__((noinline))                                  // like current_thread() of the bridge: a fiber may go on in another thread of the host
#endif
void set_attached(Pthread* t) {
    // Inside of the function, so that it is made when it is first needed and goes before the bridge's object, which has_ended uses. At namespace scope Windows
    // makes all of them when a thread begins, in the order in which the files happen to be linked.
    thread_local Attached attached;
    attached.pthread = t;
}

Pthread& attach(Thread& thread) {
    Pthread& t = new_pthread();
    t.name = thread.name;
    uint32_t none = 0;                                      // the title's first thread is the first of the bridge's that comes here
    if (thread.host && (g_main.compare_exchange_strong(none, thread.id) || none == thread.id)) {
        t.priority = program_parameters().main_thread_priority;
        t.references = 2;                                   // it can be joined, as those that pthread_create starts
    } else t.detached = true;
    has_begun(t, thread);
    thread.owner = &t;
    announce(t);
    set_attached(&t);
    return t;
}

}  // namespace

uint32_t main_thread_id() { return g_main; }

Pthread& new_pthread() { return *stable<PthreadMemory>().take(); }

void announce(Pthread& t) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    r.known.insert(&t);
}

void forget(Pthread& t) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    r.known.erase(&t);
}

void release(Pthread& t) {
    if (t.references.fetch_sub(1) != 1) return;
    forget(t);
    stable<PthreadMemory>().give(static_cast<PthreadMemory*>(&t));
}

std::vector<Pthread*> everybody() {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    return {r.known.begin(), r.known.end()};
}

void has_begun(Pthread& t, Thread& thread) {
    std::lock_guard lock(t.mutex);
    t.id = thread.id;
    t.stack_low = thread.stack_low;
    t.stack_bytes = thread.stack_high - thread.stack_low;
    t.thread = &thread;
    thread.tcb->thread = &t;
    if (!t.titles_stack) note_range(t.stack_low, t.stack_bytes, RangeKind::Stack, kCpuRead | kCpuWrite, t.name.c_str());
}

void has_ended(Pthread& t, uint64_t result) {
    if (!t.titles_stack) forget_range(t.stack_low, t.stack_bytes);
    {
        std::lock_guard lock(t.mutex);
        if (!t.started_here) {
            set_attached(nullptr);
            if (Thread* const thread = current_thread_or_null()) {          // null: the host's thread is ending, and the bridge's object went before it
                thread->owner = nullptr;                    // what still runs here (exit handlers) gets a new Pthread if it asks
                thread->tcb->thread = nullptr;
            }
        }
        t.result = result;
        t.finished = true;
        t.thread = nullptr;
        if (t.detached) forget(t);
        if (t.joiner) wake(*t.joiner);
    }
    t.ended.notify_all();
    { std::lock_guard lock(t.parking); }                    // who suspends it looks at `finished` with this lock
    t.unpark.notify_all();
    release(t);
}

}  // namespace threads

Pthread& self() {
    Thread& thread = current_thread();
    return thread.owner ? *static_cast<Pthread*>(thread.owner) : threads::attach(thread);
}

Pthread* from_handle(uint64_t handle) {
    threads::Registry& r = threads::registry();
    Pthread* const t = threads::object_at<Pthread>(handle);
    std::lock_guard lock(r.mutex);
    return r.known.count(t) ? t : nullptr;
}

void attend(Pthread& t) {
    while (t.attention.exchange(0)) {                       // before looking: what is asked from here on sets it again
        if (const uint32_t signal = t.pending_signal.exchange(0)) {
            if (auto* deliver = threads::g_deliver.load()) deliver(t, signal);
            else NUE_LOGW("ps4", "signal %u for thread \"%s\": nothing in this program delivers signals", signal, t.name.c_str());
        }
        {
            std::unique_lock lock(t.parking);
            t.asleep = t.suspended;
            if (t.suspended) t.unpark.notify_all();
            while (t.suspended) t.unpark.wait(lock);
            t.asleep = false;
        }
        if (t.cancel_asynchronous && t.cancel_pending && t.cancel_enabled && !t.exiting) threads::leave(current(), t, threads::kCanceled);
    }
}

void interrupt(Pthread& t) {
    t.attention = 1;
    { std::lock_guard lock(t.parking); t.interrupted = true; }
    t.unpark.notify_all();
}

void cancellation_point(Pthread& t) {
    checkpoint(t);
    if (t.cancel_pending.load(std::memory_order_acquire) && t.cancel_enabled && !t.exiting) threads::leave(current(), t, threads::kCanceled);
}

void set_signal_delivery(void (*deliver)(Pthread&, uint32_t)) { threads::g_deliver = deliver; }

}  // namespace nue::legacy::ps4::system
