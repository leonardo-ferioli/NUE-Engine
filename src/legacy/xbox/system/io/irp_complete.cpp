// The end of a request. First the drivers above hear of it, from the lowest to the highest: each left a completion routine in the location of the one below it. Then whoever asked is told
// in its own thread, by an APC of the kernel, because the status block and the buffer are that thread's.
#include "io/irps.hpp"
#include "io/requests.hpp"

#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint32_t kMultipleCompletion = 0x44;                      // the bug check
constexpr int32_t kApcBoost = 2;

bool is_error(NtStatus status) { return uint32_t(status) >= 0xC0000000; }
void clear(StackLocation& l) {                                      // but the routine, which is about to be called, and its device
    l.MinorFunction = l.Flags = l.Control = 0;
    for (uint32_t& p : l.Parameters) p = 0;
    l.FileObject = 0;
}

// In the thread that asked. `file`: its file object, 0 for a request that has none.
void finish(Kernel& k, uint32_t irp, uint32_t file, uint32_t thread) {
    const Irp i = *k.ptr<Irp>(irp);                                 // the tail of the one in memory may be an APC by now
    unqueue_irp(k, irp);
    FileObject* const f = file ? k.ptr<FileObject>(file) : nullptr;
    const bool synchronous = i.Flags & kIrpSynchronous || (f && f->Flags & kSynchronousFile), created = i.Flags & kIrpCreate;
    // An error that the driver returned: the caller has it already, and nobody waits.
    const bool told = is_error(i.IoStatus.Status) && !i.PendingReturned;
    bool freed = false;
    if (!told) {
        if (i.UserIosb) *k.ptr<IoStatusBlock>(i.UserIosb) = i.IoStatus;
        if (i.UserEvent) k.dispatcher.set_event(i.UserEvent);
        if (f && (!i.UserEvent || synchronous)) {
            f->FinalStatus = i.IoStatus.Status;
            k.dispatcher.set_event(file + uint32_t(offsetof(FileObject, Event)));
        }
        if (i.UserApcRoutine && !created && thread) {
            const IrpRoutines& ours = k.state<IrpRoutines>();
            constexpr uint32_t kDispatcher = loader::ordinal_of("NtUserIoApcDispatcher");
            ke::fill_apc(k, irp + kIrpTail, thread, ours.freed, ours.drop, i.UserApcRoutine, i.UserApcRoutine == k.bridge.exports().address(kDispatcher), i.UserApcContext);
            freed = k.dispatcher.insert_apc(irp + kIrpTail, i.UserIosb, 0, kApcBoost);     // it takes the request with it
        } else if (f && f->CompletionContext && i.UserApcContext && !created) {
            const CompletionContext c = *k.ptr<CompletionContext>(f->CompletionContext);
            k.dispatcher.post_completion(c.Port, c.Key, i.UserApcContext, i.IoStatus.Status, i.IoStatus.Information);
        }
    }
    if (f) {                                                        // what the call held; a request that somebody built holds nothing
        if (i.UserEvent && !(i.Flags & kIrpSynchronous)) k.objects.dereference(i.UserEvent);
        if (!created) k.objects.dereference(file);
    }
    if (!freed) k.free(irp);
}
void IrpFinish(X86Context& ctx, uint32_t apc, uint32_t, uint32_t, Guest<uint32_t> file, uint32_t) {        // the APC's KernelRoutine
    Kernel& k = Kernel::of(ctx);
    const uint32_t thread = k.ptr<KApc>(apc)->Thread;
    finish(k, apc - kIrpTail, *k.ptr(file), thread);
}
void IrpDrop(X86Context& ctx, uint32_t apc) { Kernel::of(ctx).free(apc - kIrpTail); }       // its thread ended
void IrpFreed(X86Context& ctx, uint32_t apc, uint32_t, uint32_t, uint32_t, uint32_t) { Kernel::of(ctx).free(apc - kIrpTail); }     // the caller's routine comes next

void IofCompleteRequest(X86Context& ctx, uint32_t irp, int8_t boost) { complete_irp(ctx, irp, boost); }
}  // namespace

void complete_irp(X86Context& ctx, uint32_t irp, int8_t boost) {
    Kernel& k = Kernel::of(ctx);
    Irp& i = *k.ptr<Irp>(irp);
    if (i.CurrentLocation > i.StackCount + 1 || i.Type != kIoIrp) {
        constexpr uint32_t kBugCheck = loader::ordinal_of("KeBugCheckEx");
        x86::call_guest(ctx, k.bridge.exports().address(kBugCheck), {kMultipleCompletion, irp, 0, 0, 0});
    }
    uint32_t below = i.CurrentStackLocation;                        // the location of the driver that is done
    for (;;) {
        ++i.CurrentLocation;
        i.CurrentStackLocation += uint32_t(sizeof(StackLocation));
        if (i.CurrentLocation > i.StackCount + 1) break;
        StackLocation& l = *k.ptr<StackLocation>(below);
        const uint8_t control = l.Control;
        if (control & kLocationMustComplete) k.log_once("xboxkrnl: a request that a driver marked with IoMarkIrpMustComplete ends as any other. What the console does with the mark is not known here");
        i.PendingReturned = control & kLocationPending;
        const bool above = i.CurrentLocation <= i.StackCount;       // there is a driver above, not only who asked
        clear(l);
        if (l.CompletionRoutine && control & (i.IoStatus.Status >= 0 ? kOnSuccess : kOnError)) {
            const NtStatus status = NtStatus(x86::call_guest(ctx, l.CompletionRoutine, {above ? location(k, irp).DeviceObject : 0, irp, l.Context}));
            if (status == kStatusMoreProcessingRequired) return;          // the request is the routine's again
        } else if (i.PendingReturned && above) location(k, irp).Control |= kLocationPending;
        below += uint32_t(sizeof(StackLocation));
    }

    if (i.Flags & kIrpClose) {                                      // whoever closes a file waits for it and frees the request itself
        *k.ptr<IoStatusBlock>(i.UserIosb) = i.IoStatus;
        return;
    }
    if (i.Flags & kIrpDeferCompletion && !i.PendingReturned) return;        // the caller does the rest when it has the status
    const uint32_t thread = i.Thread, file = i.OriginalFileObject;
    if (!k.processor().find(thread)) return finish(k, irp, file, 0);
    const IrpRoutines& ours = k.state<IrpRoutines>();
    ke::fill_apc(k, irp + kIrpTail, thread, ours.finish, ours.drop, 0, 0, 0);
    if (!k.dispatcher.insert_apc(irp + kIrpTail, file, 0, boost)) k.free(irp);
    else ke::look(k);                                               // for this thread: before the call returns, if the IRQL lets it
}

void add_irp_completion(Kernel& k) {
    Exports& e = k.bridge.exports();
    k.state<IrpRoutines>() = {e.callback(&x86::host_function<&IrpFinish>, "the end of a request"), e.callback(&x86::host_function<&IrpDrop>, "the rundown of a request"),
                              e.callback(&x86::host_function<&IrpFreed>, "the end of a request's APC")};
    NUE_XBOX_EXPORT(e, IofCompleteRequest);
}

}  // namespace nue::legacy::xbox::system::io
