// Timers, and the time limits of waits. On the console the clock's interrupt sees that something is due and queues a DPC, which does the work: so at IRQL 2 and above
// time passes but no timer is signaled and no wait runs out. Here the processor calls at the exact time, and what is due goes to such a DPC as well.
#include "ke/dispatcher_impl.hpp"

namespace nue::legacy::xbox::system {
using namespace ke;

void Dispatcher::Impl::ring(Due d) {
    due.push_back(d);
    k.processor().queue_dpc(clock_dpc, 0, 0);
}
void Dispatcher::expire() {
    Impl& i = *impl_;
    while (!i.due.empty()) {
        const Impl::Due d = i.due.front();
        i.due.pop_front();
        if (d.waiter) i.end(*d.waiter, Impl::Waiter::State::Over, uint32_t(kStatusTimeout));
        else i.timer_is_due(d.timer);
    }
}

void Dispatcher::Impl::arm(uint32_t address, Timer& t) {
    if (t.event) k.processor().cancel(std::exchange(t.event, 0));
    const uint64_t units = t.when / 100;
    KTimer& g = *k.ptr<KTimer>(address);
    g.Header.Inserted = 1;
    g.DueTimeLow = uint32_t(units);
    g.DueTimeHigh = uint32_t(units >> 32);
    if (t.when == kForever) return;
    t.event = k.processor().at(t.when, [this, address] {
        timers.at(address).event = 0;
        ring({nullptr, address});
    });
}
void Dispatcher::Impl::timer_is_due(uint32_t address) {
    KTimer& g = *k.ptr<KTimer>(address);
    g.Header.SignalState = 1;
    if (g.Period > 0) {
        // From when it was due, not from now, so that it does not drift; but what a host that was busy elsewhere missed is not made up for.
        Timer& t = timers.at(address);
        const uint64_t period = uint64_t(g.Period) * 1'000'000, now = k.processor().now();
        t.when = t.when + period > now ? t.when + period : now + period;
        t.date = 0;
        arm(address, t);
    } else {
        g.Header.Inserted = 0;
        timers.erase(address);
    }
    k.dispatcher.signaled(address);
    const uint64_t date = k.system_time();
    if (g.Dpc) k.processor().queue_dpc(g.Dpc, uint32_t(date), uint32_t(date >> 32));        // last: it may run at once
}

bool Dispatcher::set_timer(uint32_t timer, int64_t due, int32_t period_ms, uint32_t dpc) {
    timer = plain(timer);
    const bool was = cancel_timer(timer);
    KTimer& g = *kernel_.ptr<KTimer>(timer);
    g.Header.SignalState = 0;
    g.Header.Absolute = due > 0;
    g.Period = period_ms;
    g.Dpc = dpc;
    Impl::Timer& t = impl_->timers[timer];
    t.when = deadline(&due);
    t.date = due > 0 ? due : 0;
    if (t.when > kernel_.processor().now()) impl_->arm(timer, t);
    else impl_->timer_is_due(timer);
    return was;
}
bool Dispatcher::cancel_timer(uint32_t timer) {
    timer = plain(timer);
    const auto t = impl_->timers.find(timer);
    if (t == impl_->timers.end()) return false;                     // what the header says is not looked at: its memory may be new
    if (t->second.event) kernel_.processor().cancel(t->second.event);
    impl_->timers.erase(t);
    std::erase_if(impl_->due, [&](const Impl::Due& d) { return d.timer == timer; });
    kernel_.ptr<KTimer>(timer)->Header.Inserted = 0;
    return true;
}

}  // namespace nue::legacy::xbox::system
