// Events, mutants and semaphores: how their state changes. Who waited for it goes on (Dispatcher::signaled).
#include "ke/dispatcher_impl.hpp"

namespace nue::legacy::xbox::system {
using namespace ke;

// ---------------------------------------------------------------------------------------------------- events
int32_t Dispatcher::set_event(uint32_t event, int32_t boost) {
    const int32_t before = std::exchange(kernel_.ptr<KEvent>(event)->Header.SignalState, 1);
    signaled(event, boost);
    return before;
}
int32_t Dispatcher::reset_event(uint32_t event) { return std::exchange(kernel_.ptr<KEvent>(event)->Header.SignalState, 0); }
int32_t Dispatcher::pulse_event(uint32_t event, int32_t boost) {
    const int32_t before = set_event(event, boost);
    reset_event(event);
    return before;
}
uint32_t Dispatcher::set_event_for_first(uint32_t event) {
    const auto list = impl_->waiting.find(plain(event));
    const uint32_t first = list == impl_->waiting.end() ? 0 : list->second.front()->thread.kthread;
    set_event(event);
    return first;
}

// ---------------------------------------------------------------------------------------------------- mutants
// SignalState is 1 when nobody has it, 0 with an owner, and one less each time the owner takes it again. A thread's mutants are in a list, so that its end can give them up.
void Dispatcher::Impl::link_mutant(uint32_t mutant, uint32_t kthread) {
    KMutant& m = *k.ptr<KMutant>(mutant);
    m.OwnerThread = kthread;
    insert_before(k, k.ptr<ListEntry>(kthread + uint32_t(offsetof(KThread, MutantListHead)))->Flink, plain(mutant) + uint32_t(offsetof(KMutant, MutantListEntry)));
}
void Dispatcher::Impl::unlink_mutant(uint32_t mutant) {
    if (!std::exchange(k.ptr<KMutant>(mutant)->OwnerThread, 0u)) return;
    remove_entry(k, plain(mutant) + uint32_t(offsetof(KMutant, MutantListEntry)));
}
void Dispatcher::own_mutant(uint32_t mutant) {
    kernel_.ptr<KMutant>(mutant)->Header.SignalState = 0;
    impl_->link_mutant(mutant, kernel_.processor().current().kthread);
}
NtStatus Dispatcher::release_mutant(uint32_t mutant, bool abandoned, int32_t* previous) {
    KMutant& m = *kernel_.ptr<KMutant>(mutant);
    if (!abandoned && m.OwnerThread != kernel_.processor().current().kthread) return m.Abandoned ? kStatusAbandonedWait : kStatusMutantNotOwned;
    if (previous) *previous = m.Header.SignalState;
    if (abandoned) {
        m.Header.SignalState = 1;
        m.Abandoned = 1;
    } else ++m.Header.SignalState;
    if (m.Header.SignalState != 1) return kStatusSuccess;
    impl_->unlink_mutant(mutant);
    signaled(mutant);
    return kStatusSuccess;
}

// ---------------------------------------------------------------------------------------------------- semaphores
NtStatus Dispatcher::release_semaphore(uint32_t semaphore, int32_t count, int32_t* previous, int32_t boost) {
    KSemaphore& s = *kernel_.ptr<KSemaphore>(semaphore);
    if (count < 0 || int64_t(s.Header.SignalState) + count > s.Limit) return kStatusSemaphoreLimit;
    if (previous) *previous = s.Header.SignalState;
    s.Header.SignalState += count;
    signaled(semaphore, boost);
    return kStatusSuccess;
}

}  // namespace nue::legacy::xbox::system
