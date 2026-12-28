// Threads from their first moment to their last. The processor makes them and runs them (bridge/processor.hpp); here each becomes an object with handles, tells the
// routines that the title registered, and at its end lets go of whoever waits for it.
//
// What keeps a thread: its running, its thread id, which is a handle of its own as on the console, and whatever the title holds. Its memory goes with the last of them.
#include "ps/process.hpp"

#include "ke/ke.hpp"

#include <algorithm>
#include <vector>

namespace nue::legacy::xbox::system::ps {
namespace {
constexpr size_t kMostRoutines = 8;
constexpr uint32_t kSmallestStack = 12u << 10;
constexpr uint32_t kInProcess = uint32_t(offsetof(KThread, ThreadListEntry));

struct Threads {
    Processor* processor = nullptr;                                 // whose hooks are set
    std::vector<uint32_t> routines;                                 // PsSetCreateThreadNotifyRoutine
    ~Threads() {
        if (!processor) return;
        processor->on_create = nullptr;
        processor->on_end = nullptr;
    }
};

void notify(Kernel& k, const Thread& t, bool created) {
    const std::vector<uint32_t> routines = k.state<Threads>().routines;
    for (const uint32_t r : routines) x86::call_guest(k.processor().current().ctx, r, {t.kthread, t.id, created ? 1u : 0u});
}

// What the processor filled in is what recompiled code needs; the rest of the block is for a title that looks.
void created(Kernel& k, Thread& t) {
    EThread& e = *k.ptr<EThread>(t.kthread);
    const uint32_t owner = process(k);
    const KProcess& p = *k.ptr<KProcess>(owner);
    e.Tcb.ApcState.Process = owner;
    e.Tcb.ApcState.ApcQueueable = 1;
    e.Tcb.Quantum = p.ThreadQuantum;
    e.Tcb.DisableBoost = p.DisableBoost;
    ke::fill_timer(k, t.kthread + uint32_t(offsetof(KThread, Timer)), 0);
    ke::fill_header(k, t.kthread + uint32_t(offsetof(KThread, SuspendSemaphore)), kSemaphoreObject, sizeof(KSemaphore), 0);
    e.Tcb.SuspendSemaphore.Limit = 2;
    ke::fill_apc(k, t.kthread + uint32_t(offsetof(KThread, SuspendApc)), t.kthread, 0, 0, 0, 0, 0);
    const uint64_t date = k.system_time();
    e.CreateTime[0] = uint32_t(date);
    e.CreateTime[1] = uint32_t(date >> 32);
    insert_before(k, owner + uint32_t(offsetof(KProcess, ThreadListHead)), t.kthread + kInProcess);
    k.objects.adopt(ObjectType::Thread, t.kthread);
    e.UniqueThread = t.id = k.objects.open(t.kthread);
    notify(k, t, true);
}
void ended(Kernel& k, Thread& t) {
    EThread& e = *k.ptr<EThread>(t.kthread);
    notify(k, t, false);
    const uint64_t date = k.system_time();
    e.ExitTime[0] = uint32_t(date);
    e.ExitTime[1] = uint32_t(date >> 32);
    remove_entry(k, t.kthread + kInProcess);
    k.dispatcher.thread_ended(t);
    k.objects.close(t.id);
    k.objects.dereference(t.kthread);                               // may be the end of `e`
}

NtStatus PsCreateSystemThreadEx(X86Context& ctx, Guest<uint32_t> handle, uint32_t extension_bytes, uint32_t stack_bytes, uint32_t tls_bytes, Guest<uint32_t> id, uint32_t start_routine,
                                uint32_t start_context, uint8_t suspended, uint8_t debugger, uint32_t system_routine) {
    Kernel& k = Kernel::of(ctx);
    if (debugger) k.log_once("xboxkrnl: a thread for the debugger, which runs as any other here");
    Thread* const t = k.processor().create({.stack_bytes = std::max(stack_bytes, kSmallestStack), .tls_bytes = tls_bytes, .extension_bytes = extension_bytes, .system_routine = system_routine,
                                            .start_routine = start_routine, .start_context = start_context, .priority = k.ptr<KProcess>(process(k))->BasePriority, .suspended = suspended != 0});
    if (!t) return kStatusInsufficientResources;
    if (id) *k.ptr(id) = t->id;
    *k.ptr(handle) = k.objects.open(t->kthread);
    k.processor().reschedule();
    return kStatusSuccess;
}
NtStatus PsCreateSystemThread(X86Context& ctx, Guest<uint32_t> handle, Guest<uint32_t> id, uint32_t start_routine, uint32_t start_context, uint8_t debugger) {
    return PsCreateSystemThreadEx(ctx, handle, 0, kSmallestStack, 0, id, start_routine, start_context, 0, debugger, 0);
}
NtStatus PsTerminateSystemThread(X86Context& ctx, NtStatus status) { Kernel::of(ctx).processor().exit(status); }
NtStatus PsSetCreateThreadNotifyRoutine(X86Context& ctx, uint32_t routine) {
    std::vector<uint32_t>& routines = Kernel::of(ctx).state<Threads>().routines;
    if (routines.size() >= kMostRoutines) return kStatusInsufficientResources;
    routines.push_back(routine);
    return kStatusSuccess;
}
}  // namespace

void add_threads(Kernel& k) {
    Processor& p = k.processor();
    k.state<Threads>().processor = &p;
    p.on_create = [&k](Thread& t) { created(k, t); };
    p.on_end = [&k](Thread& t) { ended(k, t); };
    k.objects.on_delete(ObjectType::Thread, [&k](uint32_t body) { if (Thread* t = k.processor().find(body)) k.processor().release(*t); });
    k.ptr<KThread>(p.current().kthread)->ApcState.Process = process(k);         // the thread that stands for "none"
    Exports& e = k.bridge.exports();
    NUE_XBOX_EXPORT(e, PsCreateSystemThread);
    NUE_XBOX_EXPORT(e, PsCreateSystemThreadEx);
    NUE_XBOX_EXPORT(e, PsTerminateSystemThread);
    NUE_XBOX_EXPORT(e, PsSetCreateThreadNotifyRoutine);
}

}  // namespace nue::legacy::xbox::system::ps
