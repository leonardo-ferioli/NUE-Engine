// What a title does with a thread that is there: priorities, suspension, giving way. Making and ending threads is in ps/.
#include "ke/ke.hpp"
#include "ps/process.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace nue::legacy::xbox::system::ke {
namespace {
constexpr int kRealTime = 16;                                       // half of the 32 priorities; an increment of that many "saturates"
constexpr int8_t kMostSuspensions = 0x7F;

KThread& block(Kernel& k, const Thread& t) { return *k.ptr<KThread>(t.kthread); }
int base_of_process(Kernel& k, const KThread& t) { return t.ApcState.Process ? k.ptr<KProcess>(t.ApcState.Process)->BasePriority : ps::kNormalPriority; }

uint32_t KeGetCurrentThread(X86Context& ctx) { return Kernel::of(ctx).processor().current().kthread; }

// ---------------------------------------------------------------------------------------------------- priorities
int32_t KeSetPriorityThread(X86Context& ctx, uint32_t thread, int32_t priority) {
    Kernel& k = Kernel::of(ctx);
    Thread* const t = k.processor().find(thread);
    if (!t) return 0;
    const int32_t before = block(k, *t).Priority;
    k.processor().set_priority(*t, priority);
    return before;
}
// Win32's SetThreadPriority: relative to the process, and with +-16 to the end of what an ordinary thread can have.
int32_t increment_of(Kernel& k, const KThread& t) { return t.Saturation ? t.Saturation * kRealTime : t.BasePriority - base_of_process(k, t); }
int32_t KeQueryBasePriorityThread(X86Context& ctx, Guest<KThread> thread) { return increment_of(Kernel::of(ctx), *Kernel::of(ctx).ptr(thread)); }
int32_t KeSetBasePriorityThread(X86Context& ctx, uint32_t thread, int32_t increment) {
    Kernel& k = Kernel::of(ctx);
    Thread* const t = k.processor().find(thread);
    if (!t) return 0;
    KThread& b = block(k, *t);
    const int process = base_of_process(k, b), old_base = b.BasePriority;
    const int32_t before = increment_of(k, b);
    increment = std::clamp(increment, -2 * kRealTime, 2 * kRealTime);
    b.Saturation = int8_t(std::abs(increment) >= kRealTime ? (increment > 0 ? 1 : -1) : 0);
    const int highest = process < kRealTime ? kRealTime - 1 : 31, lowest = process < kRealTime ? 1 : kRealTime;
    const int base = std::clamp(process + increment, lowest, highest);
    b.BasePriority = int8_t(base);
    b.PriorityDecrement = 0;
    // The distance that KeSetPriorityThread or a boost made stays.
    k.processor().set_priority(*t, b.Saturation ? base : std::clamp(b.Priority + base - old_base, lowest, highest));
    return before;
}
int32_t KeSetPriorityProcess(X86Context& ctx, Guest<KProcess> process, int32_t priority) {
    Kernel& k = Kernel::of(ctx);
    KProcess& p = *k.ptr(process);
    const int before = p.BasePriority, to = std::clamp(priority, 1, 31);
    p.BasePriority = int8_t(to);
    const uint32_t head = process.address + uint32_t(offsetof(KProcess, ThreadListHead));
    std::vector<Thread*> threads;
    for (uint32_t e = k.ptr<ListEntry>(head)->Flink; e != head; e = k.ptr<ListEntry>(e)->Flink) {
        if (Thread* t = k.processor().find(e - uint32_t(offsetof(KThread, ThreadListEntry)))) threads.push_back(t);
    }
    const uint8_t irql = k.processor().irql();                      // all of them, before one of them runs
    k.processor().raise_irql(std::max(irql, kDpcLevel));
    const int highest = to < kRealTime ? kRealTime - 1 : 31, lowest = to < kRealTime ? 1 : kRealTime;
    for (Thread* t : threads) {
        KThread& b = block(k, *t);
        const int base = std::clamp(b.BasePriority - before + to, lowest, highest), now = b.Priority + base - b.BasePriority;
        b.BasePriority = int8_t(base);
        k.processor().set_priority(*t, std::clamp(now, lowest, highest));
    }
    k.processor().lower_irql(irql);
    return before;
}
// Only with Processor::boosts.
void KeBoostPriorityThread(X86Context& ctx, uint32_t thread, int32_t increment) {
    Processor& p = Kernel::of(ctx).processor();
    if (Thread* const t = p.find(thread)) p.boost(*t, increment);
    p.reschedule();
}
uint32_t KeSetDisableBoostThread(X86Context& ctx, Guest<KThread> thread, uint32_t disable) {
    return std::exchange(Kernel::of(ctx).ptr(thread)->DisableBoost, uint8_t(disable != 0));
}

// ---------------------------------------------------------------------------------------------------- suspension
// One that waits leaves its wait and begins it anew afterwards: what it waits for is not given to a thread that cannot use it.
uint32_t suspend(Kernel& k, Thread& t) {
    Processor& p = k.processor();
    const uint32_t before = p.suspend(t);                           // the thread itself comes back from here when somebody resumed it
    if (&t != &p.current() && p.takes_apcs(t)) k.dispatcher.wait_again(t);
    return before;
}
uint32_t KeSuspendThread(X86Context& ctx, uint32_t thread) {
    Kernel& k = Kernel::of(ctx);
    Thread* const t = k.processor().find(thread);
    if (!t) return 0;
    if (block(k, *t).SuspendCount == kMostSuspensions) {
        k.raise(ctx, kStatusSuspendCountExceeded);
        return uint32_t(kMostSuspensions);
    }
    return suspend(k, *t);
}
uint32_t KeResumeThread(X86Context& ctx, uint32_t thread) {
    Processor& p = Kernel::of(ctx).processor();
    Thread* const t = p.find(thread);
    return t ? p.resume(*t) : 0;
}
uint32_t KeAlertResumeThread(X86Context& ctx, uint32_t thread) {
    Kernel& k = Kernel::of(ctx);
    Thread* const t = k.processor().find(thread);
    if (!t) return 0;
    k.dispatcher.alert(*t);
    const uint32_t before = k.processor().resume(*t);
    k.processor().reschedule();
    return before;
}
NtStatus NtSuspendThread(X86Context& ctx, uint32_t handle, Guest<uint32_t> previous) {
    Kernel& k = Kernel::of(ctx);
    const Held thread(k, handle, ObjectType::Thread);
    if (thread.status != kStatusSuccess) return thread.status;
    Thread* const t = k.processor().find(thread.body);
    if (!t || (t != &k.processor().current() && block(k, *t).HasTerminated)) return kStatusThreadIsTerminating;
    if (block(k, *t).SuspendCount == kMostSuspensions) return kStatusSuspendCountExceeded;
    const uint32_t before = suspend(k, *t);
    if (previous) *k.ptr(previous) = before;
    return kStatusSuccess;
}
NtStatus NtResumeThread(X86Context& ctx, uint32_t handle, Guest<uint32_t> previous) {
    Kernel& k = Kernel::of(ctx);
    const Held thread(k, handle, ObjectType::Thread);
    if (thread.status != kStatusSuccess) return thread.status;
    Thread* const t = k.processor().find(thread.body);
    const uint32_t before = t ? uint32_t(uint8_t(block(k, *t).SuspendCount)) : 0;
    if (previous) *k.ptr(previous) = before;                        // first: the other one may run before this call returns
    if (t) k.processor().resume(*t);
    return kStatusSuccess;
}

NtStatus NtYieldExecution(X86Context& ctx) { return Kernel::of(ctx).processor().yield() ? NtStatus(kStatusSuccess) : NtStatus(kStatusNoYieldPerformed); }
}  // namespace

void add_thread_calls(Exports& e) {
    NUE_XBOX_EXPORT(e, KeGetCurrentThread);
    NUE_XBOX_EXPORT(e, KeSetPriorityThread);
    NUE_XBOX_EXPORT(e, KeQueryBasePriorityThread);
    NUE_XBOX_EXPORT(e, KeSetBasePriorityThread);
    NUE_XBOX_EXPORT(e, KeSetPriorityProcess);
    NUE_XBOX_EXPORT(e, KeBoostPriorityThread);
    NUE_XBOX_EXPORT(e, KeSetDisableBoostThread);
    NUE_XBOX_EXPORT(e, KeSuspendThread);
    NUE_XBOX_EXPORT(e, KeResumeThread);
    NUE_XBOX_EXPORT(e, KeAlertResumeThread);
    NUE_XBOX_EXPORT(e, NtSuspendThread);
    NUE_XBOX_EXPORT(e, NtResumeThread);
    NUE_XBOX_EXPORT(e, NtYieldExecution);
}

}  // namespace nue::legacy::xbox::system::ke
