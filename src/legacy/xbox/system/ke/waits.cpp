// Waiting for one object or for several, and who goes on when one of them is there.
#include "ke/dispatcher_impl.hpp"

#include <algorithm>
#include <limits>

namespace nue::legacy::xbox::system {
using namespace ke;

uint64_t Dispatcher::deadline(const int64_t* timeout) const {
    if (!timeout) return kForever;
    const uint64_t now = kernel_.bridge.clock().now();
    uint64_t from = now, units = 0 - uint64_t(*timeout);
    if (*timeout > 0) {                                             // a date
        const uint64_t date = kernel_.system_time();
        if (uint64_t(*timeout) <= date) return now;
        units = uint64_t(*timeout) - date;
        from = now / 100 * 100;
    }
    return units > (kForever - from) / 100 ? kForever : from + units * 100;
}

// ---------------------------------------------------------------------------------------------------- what an object has to give
bool Dispatcher::Impl::ready(uint32_t object, uint32_t kthread) {
    if (!object) return true;
    const DispatcherHeader& h = *k.ptr<DispatcherHeader>(object);
    return h.SignalState > 0 || (h.Type == kMutantObject && k.ptr<KMutant>(object)->OwnerThread == kthread);
}
bool Dispatcher::Impl::take(uint32_t object, uint32_t kthread) {
    if (!object) return false;
    DispatcherHeader& h = *k.ptr<DispatcherHeader>(object);
    switch (h.Type) {
        case kSynchronizationEvent: case kSynchronizationTimer: h.SignalState = 0; return false;
        case kSemaphoreObject: --h.SignalState; return false;
        case kMutantObject:
            if (--h.SignalState != 0) return false;                 // its owner once more
            link_mutant(object, kthread);
            return std::exchange(k.ptr<KMutant>(object)->Abandoned, uint8_t(0)) != 0;
        default: return false;                                      // stays as it is for everybody
    }
}
// Everything is there for the thread, or nothing is touched.
std::optional<uint32_t> Dispatcher::Impl::try_now(std::span<const uint32_t> objects, bool all, uint32_t kthread) {
    if (!all) {
        for (size_t n = 0; n < objects.size(); ++n) if (ready(objects[n], kthread)) return uint32_t(n) + (take(objects[n], kthread) ? uint32_t(kStatusAbandonedWait) : 0u);
        return {};
    }
    if (objects.empty() || !std::all_of(objects.begin(), objects.end(), [&](uint32_t o) { return ready(o, kthread); })) return {};
    uint32_t result = kStatusSuccess;
    for (size_t n = 0; n < objects.size(); ++n) {
        const auto here = objects.begin() + std::ptrdiff_t(n);
        if (std::find(objects.begin(), here, objects[n]) != here) continue;             // named twice, taken once
        if (take(objects[n], kthread)) result = kStatusAbandonedWait;
    }
    return result;
}

// ---------------------------------------------------------------------------------------------------- one thread's wait
void Dispatcher::Impl::sleep(Waiter& w, uint64_t until) {
    struct Leave { Impl& i; Waiter& w; ~Leave() { if (w.state == Waiter::State::Waiting) i.forget(w); } } leave{*this, w};      // the run may end while it waits
    all_waiters.push_back(&w);
    for (const uint32_t o : w.objects) {
        if (!o) continue;
        std::vector<Waiter*>& list = waiting[plain(o)];
        if (list.empty() || list.back() != &w) list.push_back(&w);
    }
    if (until != kForever) w.event = k.processor().at(until, [this, &w] { w.event = 0; ring({&w, 0}); });
    KThread& self = block_of(w.thread);
    self.Alertable = w.alertable;
    self.WaitMode = w.user;
    self.WaitIrql = k.processor().irql();
    self.WaitTime = uint32_t(k.interrupt_time() / 10'000);
    self.WaitStatus = kStatusSuccess;
    if (self.Queue && !w.queue) leave_queue(self.Queue);
    while (w.state == Waiter::State::Waiting) k.processor().block();
    self.WaitStatus = NtStatus(w.result);
    self.Alertable = 0;
}
void Dispatcher::Impl::forget(Waiter& w) {
    std::erase(all_waiters, &w);
    for (const uint32_t o : w.objects) {
        const auto list = waiting.find(plain(o));
        if (list == waiting.end()) continue;
        std::erase(list->second, &w);
        if (list->second.empty()) waiting.erase(list);
    }
    if (w.event) k.processor().cancel(std::exchange(w.event, 0));
    std::erase_if(due, [&](const Due& d) { return d.waiter == &w; });
}
void Dispatcher::Impl::end(Waiter& w, Waiter::State state, uint32_t result, int32_t boost) {
    forget(w);
    w.state = state;
    w.result = result;
    if (const uint32_t queue = block_of(w.thread).Queue) ++k.ptr<KQueue>(queue)->CurrentCount;      // it works again
    k.processor().wake(w.thread, 0);
    k.processor().boost(w.thread, boost);
}
Dispatcher::Impl::Waiter* Dispatcher::Impl::waiter_of(const Thread& t) {
    for (Waiter* w : all_waiters) if (&w->thread == &t) return w;
    return nullptr;
}

void Dispatcher::signaled(uint32_t object, int32_t boost) {
    Impl& i = *impl_;
    object = plain(object);
    if (!i.waiting.contains(object)) return;
    const DispatcherHeader& h = *kernel_.ptr<DispatcherHeader>(object);
    if (h.Type == kQueueObject) i.give_entries(object);
    // In the order they came, as long as there is something: who gets it leaves the list, and the list goes with its last one.
    for (size_t n = 0; h.SignalState > 0;) {
        const auto list = i.waiting.find(object);
        if (list == i.waiting.end() || n >= list->second.size()) return;
        Impl::Waiter& w = *list->second[n];
        std::optional<uint32_t> result;
        if (!w.queue) result = i.try_now(w.objects, w.all, w.thread.kthread);
        if (result) i.end(w, Impl::Waiter::State::Over, *result, boost); else ++n;
    }
}

// ---------------------------------------------------------------------------------------------------- the calls
bool Dispatcher::Impl::begin(Thread& t) {
    KThread& self = block_of(t);
    if (!std::exchange(self.WaitNext, uint8_t(0))) return false;
    k.ptr<Kpcr>(t.kpcr)->Irql = self.WaitIrql;                      // what after_signal() raised. Nobody runs in between
    return true;
}
NtStatus Dispatcher::Impl::look_for_alert(const Thread& t, bool alertable, bool user) {
    KThread& self = block_of(t);
    if (!alertable) return user && self.ApcState.UserApcPending ? kStatusUserApc : kStatusSuccess;
    if (std::exchange(self.Alerted[user], uint8_t(0))) return kStatusAlerted;
    if (user && !is_empty(k, t.kthread + uint32_t(offsetof(KThread, ApcState.ApcListHead[1])))) return kStatusUserApc;
    return std::exchange(self.Alerted[0], uint8_t(0)) ? kStatusAlerted : kStatusSuccess;
}

NtStatus Dispatcher::wait(std::span<const uint32_t> objects, bool all, bool alertable, const int64_t* timeout, WaitMode mode) {
    Impl& i = *impl_;
    Thread& t = kernel_.processor().current();
    const bool user = mode == WaitMode::User || (mode == WaitMode::ByAlertable && alertable);
    const bool announced = i.begin(t);
    Impl::Waiter w{t, objects, all, alertable, user, false, timeout && *timeout > 0 ? *timeout : 0};
    const NtStatus s = i.wait(w, timeout);
    if (announced) look(kernel_);
    return s;
}
NtStatus Dispatcher::Impl::wait(Waiter& w, const int64_t* timeout) {
    Thread& t = w.thread;
    for (const uint32_t o : w.objects) {
        if (!o || k.ptr<DispatcherHeader>(o)->Type != kMutantObject) continue;
        const KMutant& m = *k.ptr<KMutant>(o);
        if (m.OwnerThread == t.kthread && m.Header.SignalState == std::numeric_limits<int32_t>::min()) return kStatusMutantLimitExceeded;
    }
    uint64_t until = k.dispatcher.deadline(timeout);
    for (;;) {
        k.dispatcher.run_kernel_apcs();
        if (const std::optional<uint32_t> result = try_now(w.objects, w.all, t.kthread)) return NtStatus(*result);
        if (const NtStatus s = look_for_alert(t, w.alertable, w.user); s != kStatusSuccess) {
            if (s == kStatusUserApc) run_user_apcs(t);
            return s;
        }
        if (until <= k.processor().now()) return kStatusTimeout;
        w.state = Waiter::State::Waiting;
        sleep(w, until);
        if (w.state == Waiter::State::Over) {
            if (NtStatus(w.result) == kStatusUserApc) run_user_apcs(t);
            return NtStatus(w.result);
        }
        if (w.date) until = k.dispatcher.deadline(&w.date);         // the date may have been changed
    }
}

NtStatus Dispatcher::delay(bool alertable, const int64_t* timeout, WaitMode mode) {
    const bool at_once = timeout && deadline(timeout) <= kernel_.processor().now();
    const NtStatus s = wait(std::span<const uint32_t>(), false, alertable, timeout, mode);
    if (s != kStatusTimeout) return s;
    if (at_once) kernel_.processor().yield();
    return kStatusSuccess;
}

void Dispatcher::wait_again(Thread& t) {
    if (Impl::Waiter* w = impl_->waiter_of(t)) impl_->end(*w, Impl::Waiter::State::Again, 0);
}

void Dispatcher::date_changed() {
    Impl& i = *impl_;
    // A wait that begins anew looks at the date again.
    const std::vector<Impl::Waiter*> now = i.all_waiters;
    for (Impl::Waiter* w : now) if (w->date) i.end(*w, Impl::Waiter::State::Again, 0);
    for (auto& [address, t] : i.timers) {
        if (!t.date) continue;
        t.when = deadline(&t.date);
        i.arm(address, t);
    }
}

}  // namespace nue::legacy::xbox::system
