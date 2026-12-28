// The dispatcher's beginning and end, and what it does when a thread ends. The rest of the class is in waits.cpp, objects.cpp, timers.cpp, apcs.cpp, queues.cpp and
// completion.cpp.
#include "ke/dispatcher_impl.hpp"

namespace nue::legacy::xbox::system {
using namespace ke;
namespace {
void on_clock(X86Context& ctx, uint32_t, uint32_t, uint32_t, uint32_t) { Kernel::of(ctx).dispatcher.expire(); }
void free_apc(X86Context& ctx, uint32_t apc, uint32_t, uint32_t, uint32_t, uint32_t) { Kernel::of(ctx).free(apc); }     // a KernelRoutine
void drop_apc(X86Context& ctx, uint32_t apc) { Kernel::of(ctx).free(apc); }                                             // a RundownRoutine
}  // namespace

Dispatcher::Impl::Impl(Kernel& kernel) : k(kernel) {
    Exports& e = k.bridge.exports();
    clock_dpc = k.allocate(sizeof(KDpc));
    KDpc& d = *k.ptr<KDpc>(clock_dpc);
    d.Type = kDpcObject;
    d.DeferredRoutine = e.callback(&x86::host_function<&on_clock>, "the kernel's timers");
    apc_free = e.callback(&x86::host_function<&free_apc>, "the kernel's end of an APC");
    apc_drop = e.callback(&x86::host_function<&drop_apc>, "the kernel's end of an APC that did not run");
}
Dispatcher::Impl::~Impl() {
    for (const auto& [address, t] : timers) if (t.event) k.processor().cancel(t.event);
}

Dispatcher::Dispatcher(Kernel& kernel) : kernel_(kernel), impl_(std::make_unique<Impl>(kernel)) {
    kernel_.processor().on_apc = [this](Thread&) { run_kernel_apcs(); };
}
Dispatcher::~Dispatcher() { kernel_.processor().on_apc = nullptr; }

void Dispatcher::thread_ended(Thread& t) {
    Kernel& k = kernel_;
    KThread& self = impl_->block_of(t);
    run_kernel_apcs();
    self.ApcState.ApcQueueable = 0;
    impl_->end_apcs(t);
    timers_of_ended_thread(k, t.kthread);
    impl_->detach_queue(t);
    const uint32_t mutants = t.kthread + uint32_t(offsetof(KThread, MutantListHead));
    while (!is_empty(k, mutants)) {
        const uint32_t mutant = k.ptr<ListEntry>(mutants)->Flink - uint32_t(offsetof(KMutant, MutantListEntry));
        if (k.ptr<KMutant>(mutant)->OwnerThread != t.kthread) {
            k.bridge.log("xboxkrnl: a mutant at " + Kernel::hex(mutant) + " was made anew while thread " + Kernel::hex(t.id) + " owned it");
            make_empty(k, mutants);
            break;
        }
        release_mutant(mutant, true);
    }
    self.Header.SignalState = 1;
    signaled(t.kthread);
}

}  // namespace nue::legacy::xbox::system
