// Asynchronous procedure calls. A KApc lies in one of its thread's two lists. One of the user's mode runs when the thread waits alertably; the wait then ends. One of the
// kernel's mode comes in wherever its thread is: if that waits, it runs the call and waits on. Those without a NormalRoutine ("special") run at IRQL 1 even inside a
// critical region, before the others.
#include "ke/dispatcher_impl.hpp"

namespace nue::legacy::xbox::system {
using namespace ke;
namespace {
constexpr uint32_t kEntry = uint32_t(offsetof(KApc, ApcListEntry));
uint32_t list_of(uint32_t kthread, unsigned mode) { return kthread + uint32_t(offsetof(KThread, ApcState)) + mode * uint32_t(sizeof(ListEntry)); }
}  // namespace

// ---------------------------------------------------------------------------------------------------- into a list
bool Dispatcher::insert_apc(uint32_t kapc, uint32_t argument1, uint32_t argument2, int32_t boost) {
    Kernel& k = kernel_;
    KApc& a = *k.ptr<KApc>(kapc);
    Thread* const t = k.processor().find(a.Thread);
    if (!t || a.Inserted || !impl_->block_of(*t).ApcState.ApcQueueable) return false;
    KThread& to = impl_->block_of(*t);
    const bool user = a.ApcMode != 0;
    a.SystemArgument1 = argument1;
    a.SystemArgument2 = argument2;
    uint32_t place = list_of(t->kthread, user);                     // the head: at the end
    if (!a.NormalRoutine) {                                         // before the first that has one
        const uint32_t head = place;
        for (place = k.ptr<ListEntry>(head)->Flink; place != head && !k.ptr<KApc>(place - kEntry)->NormalRoutine;) place = k.ptr<ListEntry>(place)->Flink;
    }
    insert_before(k, place, kapc + kEntry);
    a.Inserted = 1;

    Impl::Waiter* const w = impl_->waiter_of(*t);
    if (!user) {
        to.ApcState.KernelApcPending = 1;
        if (w && impl_->next_kernel_apc(*t)) impl_->end(*w, Impl::Waiter::State::Again, 0, boost);
        else k.processor().request_apc(*t);
    } else if (w && w->alertable && w->user) {
        to.ApcState.UserApcPending = 1;
        impl_->end(*w, Impl::Waiter::State::Over, uint32_t(kStatusUserApc), boost);
    }
    return true;
}
bool Dispatcher::remove_apc(uint32_t kapc) {
    KApc& a = *kernel_.ptr<KApc>(kapc);
    if (!a.Inserted) return false;
    remove_entry(kernel_, kapc + kEntry);
    a.Inserted = 0;
    return true;
}
bool Dispatcher::queue_apc(Thread& t, uint32_t routine, uint32_t context, uint32_t argument1, uint32_t argument2) {
    if (!routine) return false;
    const uint32_t apc = kernel_.allocate(sizeof(KApc));
    if (!apc) return false;
    fill_apc(kernel_, apc, t.kthread, impl_->apc_free, impl_->apc_drop, routine, 1, context);
    if (insert_apc(apc, argument1, argument2)) return true;
    kernel_.free(apc);
    return false;
}

// ---------------------------------------------------------------------------------------------------- out of it
uint32_t Dispatcher::Impl::next_kernel_apc(const Thread& t) {
    const uint32_t head = list_of(t.kthread, 0);
    if (is_empty(k, head) || k.ptr<Kpcr>(t.kpcr)->Irql >= kApcLevel) return 0;
    const uint32_t apc = k.ptr<ListEntry>(head)->Flink - kEntry;
    const KThread& self = block_of(t);
    if (k.ptr<KApc>(apc)->NormalRoutine && (self.KernelApcDisable || self.ApcState.KernelApcInProgress)) return 0;
    return apc;
}
void Dispatcher::Impl::run_apc(Thread& t, uint32_t apc) {
    const KApc a = *k.ptr<KApc>(apc);                               // its KernelRoutine may free it
    k.dispatcher.remove_apc(apc);
    k.processor().interrupt_current([&](X86Context& ctx) {
        Processor& p = k.processor();
        // One normal APC of the kernel at a time. From before its KernelRoutine: when the IRQL falls behind that one, the next in the list must not get in front of its NormalRoutine.
        struct InProgress {
            uint8_t* flag;
            ~InProgress() { if (flag) *flag = 0; }
        } busy{a.ApcMode || !a.NormalRoutine ? nullptr : &block_of(t).ApcState.KernelApcInProgress};
        if (busy.flag) *busy.flag = 1;
        struct { uint32_t routine, context, argument1, argument2; } call{a.NormalRoutine, a.NormalContext, a.SystemArgument1, a.SystemArgument2};
        if (a.KernelRoutine) {                                      // may change all four
            const uint32_t at = ctx.esp.u32 -= sizeof(call);
            *k.ptr<decltype(call)>(at) = call;
            const uint8_t before = p.raise_irql(kApcLevel);
            x86::call_guest(ctx, a.KernelRoutine, {apc, at, at + 4, at + 8, at + 12});
            call = *k.ptr<decltype(call)>(at);
            p.lower_irql(before);
        }
        if (!call.routine) return;
        x86::call_guest(ctx, call.routine, {call.context, call.argument1, call.argument2});
    });
}
void Dispatcher::run_kernel_apcs() {
    Thread& t = kernel_.processor().current();
    if (is_empty(kernel_, list_of(t.kthread, 0)) || kernel_.processor().in_interrupt()) return;
    impl_->block_of(t).ApcState.KernelApcPending = 0;
    while (const uint32_t apc = impl_->next_kernel_apc(t)) impl_->run_apc(t, apc);
}
void Dispatcher::Impl::run_user_apcs(Thread& t) {
    const uint32_t head = list_of(t.kthread, 1);
    while (!is_empty(k, head)) run_apc(t, k.ptr<ListEntry>(head)->Flink - kEntry);      // also those that come in meanwhile
    block_of(t).ApcState.UserApcPending = 0;
}
bool Dispatcher::run_apcs() {
    Thread& t = kernel_.processor().current();
    if (is_empty(kernel_, list_of(t.kthread, 1))) return false;
    impl_->run_user_apcs(t);
    return true;
}
void Dispatcher::Impl::end_apcs(Thread& t) {
    for (const unsigned mode : {0u, 1u}) {
        const uint32_t head = list_of(t.kthread, mode);
        while (!is_empty(k, head)) {
            const uint32_t apc = k.ptr<ListEntry>(head)->Flink - kEntry;
            k.dispatcher.remove_apc(apc);
            if (const uint32_t rundown = k.ptr<KApc>(apc)->RundownRoutine) x86::call_guest(t.ctx, rundown, {apc});
        }
    }
    block_of(t).ApcState.KernelApcPending = block_of(t).ApcState.UserApcPending = 0;
}

// ---------------------------------------------------------------------------------------------------- alerts
bool Dispatcher::alert(Thread& t, WaitMode mode) {
    const bool user = mode == WaitMode::User;
    uint8_t& flag = impl_->block_of(t).Alerted[user];
    if (flag) return true;
    Impl::Waiter* const w = impl_->waiter_of(t);
    if (w && w->alertable && (!user || w->user)) impl_->end(*w, Impl::Waiter::State::Over, uint32_t(kStatusAlerted));
    else flag = 1;
    return false;
}
// Whether the thread was alerted. A user APC that is there only gets a mark: the next wait of the user's mode takes it, alertable or not.
bool Dispatcher::test_alert(WaitMode mode) {
    Thread& t = kernel_.processor().current();
    KThread& self = impl_->block_of(t);
    const bool user = mode == WaitMode::User;
    if (std::exchange(self.Alerted[user], uint8_t(0))) return true;
    if (user && !is_empty(kernel_, list_of(t.kthread, 1))) self.ApcState.UserApcPending = 1;
    return false;
}

}  // namespace nue::legacy::xbox::system
