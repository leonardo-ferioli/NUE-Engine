// The condition variables, reader-writer locks and semaphores of _umtx_op.
#include "sync/address_wait.hpp"
#include "sync/umtx.hpp"

#include "nue_legacy/ps4/bridge/errors.hpp"

namespace nue::legacy::ps4::system::sync {
namespace {

constexpr uint32_t kAllOfThem = ~uint32_t(0);

// One more of those that a lock keeps waiting, counted in the title's memory. When the last one leaves, the bit goes that says there are any.
class Blocked {
public:
    Blocked(Urwlock& l, uint32_t& count, uint32_t bit) : l_(l), count_(count), bit_(bit) { std::lock_guard lock(place_of(&l_).guard); ++count_; }
    ~Blocked() {
        std::lock_guard lock(place_of(&l_).guard);
        if (!--count_) word_at<uint32_t>(&l_.state).fetch_and(~bit_, std::memory_order_acq_rel);
    }
    Blocked(const Blocked&) = delete;
    Blocked& operator=(const Blocked&) = delete;
private:
    Urwlock& l_;
    uint32_t& count_;
    const uint32_t bit_;
};

// Waits for as long as `state` has any of `stops`, after saying so with `bit`.
int32_t wait_for_state(Urwlock& l, At kind, uint32_t stops, uint32_t bit, int64_t deadline) {
    std::atomic<uint32_t>& state = word_at<uint32_t>(&l.state);
    return wait_at(&l, kind, deadline, [&] {
        uint32_t s = state.load(std::memory_order_acquire);
        while (s & stops) if ((s & bit) || state.compare_exchange_weak(s, s | bit, std::memory_order_acq_rel)) return true;
        return false;
    });
}

}  // namespace

int32_t ucond_wait(Ucond* c, Umutex* m, int64_t deadline) {
    AddressPlace& place = place_of(c);
    std::atomic<uint32_t>& has_waiters = word_at<uint32_t>(&c->has_waiters);
    AddressWaiter w(self(), c, At::Condition);
    {
        std::lock_guard lock(place.guard);
        place.waiters.push(w);
        has_waiters.store(1);
    }
    int32_t error = umutex_unlock(m);                                       // from here on a signal finds this thread
    if (!error) error = wait_in(place, w, deadline);
    if (!error) return 0;
    std::lock_guard lock(place.guard);
    if (w.queued) place.waiters.remove(w);                                  // it was not its mutex
    else if (error != kETIMEDOUT) return 0;                                 // and it has been woken all the same
    if (!waiting_at(place, c, At::Condition)) has_waiters.store(0);
    return error;
}
int32_t ucond_signal(Ucond* c, bool all) {
    AddressPlace& place = place_of(c);
    std::lock_guard lock(place.guard);
    wake_at(place, c, At::Condition, all ? kAllOfThem : 1);
    if (!waiting_at(place, c, At::Condition)) word_at<uint32_t>(&c->has_waiters).store(0);
    return 0;
}

int32_t urwlock_read(Urwlock* l, uint32_t flags, int64_t deadline) {
    std::atomic<uint32_t>& state = word_at<uint32_t>(&l->state);
    const uint32_t stops = (flags | l->flags) & kPrefersReaders ? kWriter : kWriter | kWritersWait;
    int32_t error = 0;
    for (;;) {
        uint32_t s = state.load(std::memory_order_acquire);
        while (!(s & stops)) {
            if ((s & kReaders) == kReaders) return kEAGAIN;
            if (state.compare_exchange_weak(s, s + 1, std::memory_order_acq_rel)) return 0;
        }
        if (error) return error;
        Blocked blocked(*l, l->blocked_readers, kReadersWait);
        error = wait_for_state(*l, At::Readers, stops, kReadersWait, deadline);
    }
}
int32_t urwlock_write(Urwlock* l, int64_t deadline) {
    std::atomic<uint32_t>& state = word_at<uint32_t>(&l->state);
    int32_t error = 0;
    for (;;) {
        uint32_t s = state.load(std::memory_order_acquire);
        while (!(s & (kWriter | kReaders))) if (state.compare_exchange_weak(s, s | kWriter, std::memory_order_acq_rel)) return 0;
        if (error) {
            AddressPlace& place = place_of(l);
            std::lock_guard lock(place.guard);                              // readers that stepped back for this one need not any more
            if (!(state.load(std::memory_order_acquire) & (kWriter | kWritersWait))) wake_at(place, l, At::Readers, kAllOfThem);
            return error;
        }
        Blocked blocked(*l, l->blocked_writers, kWritersWait);
        error = wait_for_state(*l, At::Writers, kWriter | kReaders, kWritersWait, deadline);
    }
}
int32_t urwlock_unlock(Urwlock* l) {
    std::atomic<uint32_t>& state = word_at<uint32_t>(&l->state);
    uint32_t s = state.load(std::memory_order_relaxed), then;
    do {
        if (s & kWriter) then = s & ~kWriter;
        else if (s & kReaders) then = s - 1;
        else return kEPERM;
    } while (!state.compare_exchange_weak(s, then, std::memory_order_acq_rel));
    if (!(then & (kWritersWait | kReadersWait))) return 0;
    const bool readers_first = (l->flags & kPrefersReaders) != 0;
    const bool writer = (then & kWritersWait) && !(readers_first && (then & kReadersWait));
    AddressPlace& place = place_of(l);
    std::lock_guard lock(place.guard);
    if (writer) wake_at(place, l, At::Writers, 1);
    else wake_at(place, l, At::Readers, kAllOfThem);
    return 0;
}

int32_t usem_wait(Usemaphore* s, int64_t deadline) {
    return wait_at(s, At::Semaphore, deadline, [s] {
        word_at<uint32_t>(&s->has_waiters).store(1);                        // before the count is looked at: who posts adds first and looks at this after
        return word_at<uint32_t>(&s->count).load() == 0;
    });
}
int32_t usem_wake(Usemaphore* s) {
    AddressPlace& place = place_of(s);
    std::lock_guard lock(place.guard);
    wake_at(place, s, At::Semaphore, 1);
    if (!waiting_at(place, s, At::Semaphore)) word_at<uint32_t>(&s->has_waiters).store(0);
    return 0;
}

}  // namespace nue::legacy::ps4::system::sync
