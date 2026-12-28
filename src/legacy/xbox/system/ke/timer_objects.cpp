// Timers with a handle. One may have an APC routine: each time the timer is due its DPC queues that APC to the thread that set it.
#include "ke/ke.hpp"

#include <set>

namespace nue::legacy::xbox::system::ke {
namespace {
struct TimerObject { KTimer timer; KDpc dpc; KApc apc; };
constexpr uint32_t kDpc = uint32_t(offsetof(TimerObject, dpc)), kApc = uint32_t(offsetof(TimerObject, apc));

struct TimersWithApc {
    std::set<uint32_t> bodies;
    uint32_t routine = 0;                                           // of the DPC
};
void queue_apc_of_timer(X86Context& ctx, uint32_t, uint32_t body, uint32_t low, uint32_t high) { Kernel::of(ctx).dispatcher.insert_apc(body + kApc, low, high); }

// It is not due any more, and what an earlier time left behind goes too.
bool stop(Kernel& k, uint32_t body) {
    const bool was = k.dispatcher.cancel_timer(body);
    if (k.state<TimersWithApc>().bodies.erase(body)) {
        k.processor().remove_dpc(body + kDpc);
        k.dispatcher.remove_apc(body + kApc);
    }
    return was;
}

NtStatus NtCreateTimer(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes, uint32_t type) {
    Kernel& k = Kernel::of(ctx);
    if (type > 1) return kStatusInvalidParameter;
    return make_object(k, ObjectType::Timer, sizeof(TimerObject), attributes, handle, [&](uint32_t body) { fill_timer(k, body, type); });
}
NtStatus NtSetTimerEx(X86Context& ctx, uint32_t handle, Guest<int64_t> due, uint32_t routine, uint8_t mode, uint32_t context, uint8_t resume, int32_t period, Guest<uint8_t> previous) {
    Kernel& k = Kernel::of(ctx);
    if (period < 0) return kStatusInvalidParameter;
    const Held timer(k, handle, ObjectType::Timer);
    if (timer.status != kStatusSuccess) return timer.status;
    const uint32_t body = timer.body;
    const int64_t when = *k.ptr(due);
    TimerObject& t = *k.ptr<TimerObject>(body);
    const bool state = t.timer.Header.SignalState != 0;
    stop(k, body);
    if (routine) {
        t.dpc = {.Type = kDpcObject, .Inserted = 0, .Padding = 0, .DpcListEntry = {}, .DeferredRoutine = k.state<TimersWithApc>().routine, .DeferredContext = body,
                 .SystemArgument1 = 0, .SystemArgument2 = 0};
        fill_apc(k, body + kApc, k.processor().current().kthread, 0, 0, routine, mode, context);
        k.state<TimersWithApc>().bodies.insert(body);
    }
    k.dispatcher.set_timer(body, when, period, routine ? body + kDpc : 0);
    if (previous) *k.ptr(previous) = state;
    k.processor().reschedule();
    if (resume) return kStatusTimerResumeIgnored;                   // the console does not sleep, so there is nothing to wake it from
    return kStatusSuccess;
}
NtStatus NtCancelTimer(X86Context& ctx, uint32_t handle, Guest<uint8_t> state) {
    Kernel& k = Kernel::of(ctx);
    const Held timer(k, handle, ObjectType::Timer);
    if (timer.status != kStatusSuccess) return timer.status;
    stop(k, timer.body);
    if (state) *k.ptr(state) = k.ptr<KTimer>(timer.body)->Header.SignalState != 0;
    return kStatusSuccess;
}
struct TimerBasicInformation { int64_t RemainingTime; uint8_t TimerState; };
NtStatus NtQueryTimer(X86Context& ctx, uint32_t handle, Guest<TimerBasicInformation> out) {
    Kernel& k = Kernel::of(ctx);
    const Held timer(k, handle, ObjectType::Timer);
    if (timer.status != kStatusSuccess) return timer.status;
    const KTimer& t = *k.ptr<KTimer>(timer.body);
    TimerBasicInformation& to = *k.ptr(out);
    to.RemainingTime = int64_t((uint64_t(t.DueTimeHigh) << 32 | t.DueTimeLow) - k.interrupt_time());        // below 0 once it was due
    to.TimerState = t.Header.SignalState != 0;
    return kStatusSuccess;
}
}  // namespace

void timers_of_ended_thread(Kernel& k, uint32_t kthread) {
    const std::set<uint32_t> bodies = k.state<TimersWithApc>().bodies;
    for (const uint32_t body : bodies) if (k.ptr<TimerObject>(body)->apc.Thread == kthread) stop(k, body);
}

void add_timer_objects(Kernel& k) {
    Exports& e = k.bridge.exports();
    k.state<TimersWithApc>().routine = e.callback(&x86::host_function<&queue_apc_of_timer>, "the kernel's timers with an APC");
    k.objects.on_delete(ObjectType::Timer, [&k](uint32_t body) { stop(k, body); });
    NUE_XBOX_EXPORT(e, NtCreateTimer);
    NUE_XBOX_EXPORT(e, NtSetTimerEx);
    NUE_XBOX_EXPORT(e, NtCancelTimer);
    NUE_XBOX_EXPORT(e, NtQueryTimer);
}

}  // namespace nue::legacy::xbox::system::ke
