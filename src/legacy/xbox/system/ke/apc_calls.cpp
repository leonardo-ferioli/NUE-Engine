// APCs, critical regions and alerts, and the APC routine of the title's asynchronous file calls. The work is in apcs.cpp.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {

void fill_apc(Kernel& k, uint32_t apc, uint32_t kthread, uint32_t kernel_routine, uint32_t rundown_routine, uint32_t normal_routine, uint8_t mode, uint32_t context) {
    KApc& a = *k.ptr<KApc>(apc);
    a = {};
    a.Type = kApcObject;
    a.ApcMode = int8_t(normal_routine ? mode : 0);                  // "special": only the kernel has them
    a.Thread = kthread;
    a.KernelRoutine = kernel_routine;
    a.RundownRoutine = rundown_routine;
    a.NormalRoutine = normal_routine;
    a.NormalContext = normal_routine ? context : 0;
}

namespace {
KThread& self(Kernel& k) { return *k.ptr<KThread>(k.processor().current().kthread); }

void KeInitializeApc(X86Context& ctx, Guest<KApc> apc, uint32_t thread, uint32_t kernel_routine, uint32_t rundown_routine, uint32_t normal_routine, uint8_t mode, uint32_t context) {
    fill_apc(Kernel::of(ctx), apc.address, thread, kernel_routine, rundown_routine, normal_routine, mode, context);
}
uint8_t KeInsertQueueApc(X86Context& ctx, Guest<KApc> apc, uint32_t argument1, uint32_t argument2, int32_t increment) {
    Kernel& k = Kernel::of(ctx);
    const bool there = k.dispatcher.insert_apc(apc.address, argument1, argument2, increment);
    look(k);                                                        // one for the kernel in this thread runs before the call returns
    return there;
}
NtStatus NtQueueApcThread(X86Context& ctx, uint32_t handle, uint32_t routine, uint32_t argument1, uint32_t argument2, uint32_t argument3) {
    Kernel& k = Kernel::of(ctx);
    const Held thread(k, handle, ObjectType::Thread);
    if (thread.status != kStatusSuccess) return thread.status;
    Thread* const t = k.processor().find(thread.body);
    if (!t || !k.dispatcher.queue_apc(*t, routine, argument1, argument2, argument3)) return kStatusUnsuccessful;
    k.processor().reschedule();
    return kStatusSuccess;
}

// In a critical region the thread takes no APC of the kernel but the special ones, and is not suspended.
void KeEnterCriticalRegion(X86Context& ctx) { --self(Kernel::of(ctx)).KernelApcDisable; }
void KeLeaveCriticalRegion(X86Context& ctx) {
    Kernel& k = Kernel::of(ctx);
    if (++self(k).KernelApcDisable) return;
    Thread& t = k.processor().current();
    if (!is_empty(k, t.kthread + uint32_t(offsetof(KThread, ApcState)))) {
        self(k).ApcState.KernelApcPending = 1;
        k.processor().request_apc(t);
    }
    look(k);
}

uint8_t KeAlertThread(X86Context& ctx, uint32_t thread, uint8_t mode) {
    Kernel& k = Kernel::of(ctx);
    Thread* const t = k.processor().find(thread);
    const bool was = t && k.dispatcher.alert(*t, mode_of(mode));
    k.processor().reschedule();
    return was;
}
uint8_t KeTestAlertThread(X86Context& ctx, uint8_t mode) { return Kernel::of(ctx).dispatcher.test_alert(mode_of(mode)); }

// ReadFileEx and WriteFileEx give this as the APC routine and their completion routine as its context; the I/O status block is the beginning of the OVERLAPPED.
void NtUserIoApcDispatcher(X86Context& ctx, uint32_t completion, Guest<IoStatusBlock> status, uint32_t) {
    Kernel& k = Kernel::of(ctx);
    const IoStatusBlock s = *k.ptr(status);
    uint32_t error = 0, bytes = s.Information;
    if (s.Status < 0) {
        constexpr uint32_t kNtStatusToDosError = loader::ordinal_of("RtlNtStatusToDosError");
        error = x86::call_guest(ctx, k.bridge.exports().address(kNtStatusToDosError), {uint32_t(s.Status)});
        bytes = 0;
    }
    x86::call_guest(ctx, completion, {error, bytes, status.address});
}
}  // namespace

void add_apcs(Exports& e) {
    NUE_XBOX_EXPORT(e, KeInitializeApc);
    NUE_XBOX_EXPORT(e, KeInsertQueueApc);
    NUE_XBOX_EXPORT(e, NtQueueApcThread);
    NUE_XBOX_EXPORT(e, KeEnterCriticalRegion);
    NUE_XBOX_EXPORT(e, KeLeaveCriticalRegion);
    NUE_XBOX_EXPORT(e, KeAlertThread);
    NUE_XBOX_EXPORT(e, KeTestAlertThread);
    NUE_XBOX_EXPORT(e, NtUserIoApcDispatcher);
}

}  // namespace nue::legacy::xbox::system::ke
