#include "sync/event_queue.hpp"
#include "sync/descriptor_events.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstddef>

namespace nue::legacy::ps4::system::sync {
namespace {

constexpr int64_t kLookAgain = 2'000'000;

bool about_descriptor(int16_t filter) { return filter == kFilterRead || filter == kFilterWrite; }
bool is_timer(int16_t filter) { return filter == kFilterTimer || filter == kFilterHighResolutionTimer; }
bool always_edge(int16_t filter) { return is_timer(filter) || filter == kFilterVideoOut || filter == kFilterGraphics; }

// What a title finds in `data` of a flip or a vertical blank: when, by the low bits of the time stamp counter (12 bits); how often since somebody last looked
// (4 bits, and no further than 15); and in the upper 48 bits what came with it, the argument of the flip.
uint64_t video_data(uint64_t before, uint64_t with) {
    const uint64_t times = std::min<uint64_t>((before >> 12 & 0xF) + 1, 0xF);
    return (with & ~uint64_t(0xFFFF)) | times << 12 | (services().tsc() & 0xFFF);
}

}  // namespace

bool is_filter(int16_t filter) { return about_descriptor(filter) || always_edge(filter) || filter == kFilterFile || filter == kFilterUser; }

EventQueue::Event* EventQueue::find(uint64_t ident, int16_t filter) {
    for (const auto& e : events_) if (e->ident == ident && e->filter == filter) return e.get();
    return nullptr;
}
void EventQueue::activate(Event& e) {
    e.active = true;
    if (e.queued || e.disabled) return;
    e.queued = true;
    ready_.push_back(&e);
}
void EventQueue::drop(Event& e) {
    if (e.queued) ready_.erase(std::find(ready_.begin(), ready_.end(), &e));
    if (about_descriptor(e.filter)) --descriptors_;
    events_.erase(std::find_if(events_.begin(), events_.end(), [&e](const auto& other) { return other.get() == &e; }));
}

void EventQueue::set_timer(Event& e) {
    // The console's ordinary timers count in milliseconds, at least one. The other kind has a moment, in nanoseconds from now, and is over when it is there.
    constexpr uint64_t kMost = uint64_t(kForever) / 4, kInOne = 1'000'000;
    const uint64_t ms = std::clamp<uint64_t>(e.asked_data, 1, kMost / kInOne);
    e.period = int64_t(e.filter == kFilterTimer ? ms * kInOne : std::min(e.asked_data, kMost));
}
void EventQueue::run_timers(int64_t now) {
    for (;;) {                                                              // in the order in which they were due
        Event* first = nullptr;
        for (const auto& e : events_) if (e->next <= now && (!first || e->next < first->next)) first = e.get();
        if (!first) return;
        Event& e = *first;
        const bool once = (e.flags & kEventOneShot) || e.filter == kFilterHighResolutionTimer;
        const int64_t times = once ? 1 : (now - e.next) / e.period + 1;
        e.data += uint64_t(times);
        if (once) e.next = kForever;
        else {
            e.next += (times - 1) * e.period;
            set_timer(e);                                                   // the title may have given it another period since: it counts from now on
            e.next += e.period;
        }
        e.holds = true;
        activate(e);
    }
}
int64_t EventQueue::next_timer() const {
    int64_t next = kForever;
    for (const auto& e : events_) if (!e->disabled) next = std::min(next, e->next);
    return next;
}

int32_t EventQueue::change(const KernelEvent& c) {
    if (!is_filter(c.filter)) return kEINVAL;
    Look look;
    if (about_descriptor(c.filter) || c.filter == kFilterFile) {
        if (const std::shared_ptr<EventQueue> other = find_queue(c.ident); other.get() == this) return kEINVAL;
        look = look_at(int32_t(c.ident), c.filter == kFilterWrite);
        if (!look.error && c.filter == kFilterFile && look.object) look.error = kEINVAL;                // a socket is no file
        if (look.error) return look.error;
    }
    std::lock_guard lock(guard_);
    if (closed_) return kEBADF;
    Event* e = find(c.ident, c.filter);
    if (e && (c.flags & kEventDelete)) { drop(*e); return 0; }
    const bool fresh = !e;
    if (fresh) {
        if (!(c.flags & kEventAdd)) return kENOENT;
        e = events_.emplace_back(std::make_unique<Event>()).get();
        e->ident = c.ident;
        e->filter = c.filter;
        e->flags = uint16_t(c.flags & ~(kEventAdd | kEventDelete | kEventEnable | kEventDisable));
        if (always_edge(c.filter)) e->flags |= kEventClear;
        if (about_descriptor(c.filter)) ++descriptors_;
    }
    e->user = c.user;
    if (c.filter == kFilterUser) {
        if (c.fflags & kNoteTrigger) e->holds = true;
        const uint32_t bits = c.fflags & kNoteBits;
        switch (fresh ? uint32_t(kNoteCopy) : c.fflags & kNoteHow) {
        case kNoteAnd: e->asked &= bits; break;
        case kNoteOr: e->asked |= bits; break;
        case kNoteCopy: e->asked = bits; break;
        default: break;                                                     // the bits stay as they are
        }
        if (!fresh && (c.flags & kEventClear)) e->holds = false;            // it has not happened, after all
    } else e->asked = c.fflags;
    e->asked_data = c.data;
    if (fresh && is_timer(c.filter)) { set_timer(*e); e->next = nue_time_ns() + e->period; }
    if (about_descriptor(c.filter)) { e->object = look.object; e->holds = look.ready; e->ended = look.ended; e->data = look.bytes; }
    if (e->holds) activate(*e);
    if (c.flags & kEventDisable) e->disabled = true;
    if ((c.flags & kEventEnable) && e->disabled) { e->disabled = false; if (e->active) activate(*e); }
    wake_all(waiters_);                                                     // they look again: there may be an event, or a timer that is due earlier
    return 0;
}

bool EventQueue::trigger(uint64_t ident, int16_t filter, uint32_t fflags, uint64_t data) {
    std::lock_guard lock(guard_);
    Event* const e = find(ident, filter);
    if (!e) return false;
    switch (filter) {
    case kFilterRead: case kFilterWrite: break;                             // whoever waits asks the descriptor itself, now
    case kFilterFile:
        if (!(fflags & e->asked)) return true;
        e->fflags |= fflags & e->asked;
        break;
    case kFilterUser:
        if (fflags & kNoteBits) e->asked = fflags & kNoteBits;
        e->asked_data = data;
        break;
    case kFilterVideoOut: e->data = video_data(e->data, data); break;
    default:
        e->fflags = fflags;
        e->data = data;
        break;
    }
    if (!about_descriptor(filter)) { e->holds = true; activate(*e); }
    wake_all(waiters_);
    return true;
}

int32_t EventQueue::collect(KernelEvent* out, int32_t room) {
    int32_t n = 0;
    size_t looked = 0;
    const size_t all = ready_.size();
    std::vector<Event*> again;                                              // what stays, behind those that nobody has got yet
    while (looked < all && n < room) {
        Event& e = *ready_[looked++];
        e.queued = false;
        if (e.disabled) continue;                                           // it is in the queue again when it is enabled
        const bool once = (e.flags & kEventOneShot) != 0;
        if (!e.holds && !once) { e.active = false; continue; }
        KernelEvent& k = out[n++];
        const bool user = e.filter == kFilterUser;
        k = KernelEvent{e.ident, e.filter, uint16_t(e.flags | (e.ended ? kEventEnd : 0)), user ? e.asked : e.fflags, user ? e.asked_data : e.data, e.user};
        if (once) { again.push_back(&e); e.active = false; continue; }
        // Descriptors are asked, and an answer does not say whether more has come since the last one: kEventClear does not hold for them, and nothing is missed.
        if (!(e.flags & (kEventClear | kEventDispatch)) || about_descriptor(e.filter)) { again.push_back(&e); e.queued = true; }
        else {
            if (e.flags & kEventClear) { e.holds = false; e.data = 0; e.fflags = 0; }
            e.active = false;
        }
        if (e.flags & kEventDispatch) e.disabled = true;
    }
    ready_.erase(ready_.begin(), ready_.begin() + ptrdiff_t(looked));
    for (Event* const e : again) {
        if (e->flags & kEventOneShot) drop(*e);
        else ready_.push_back(e);
    }
    return n;
}
bool EventQueue::any_ready() const {
    for (const Event* const e : ready_) if (!e->disabled && (e->holds || (e->flags & kEventOneShot))) return true;
    return false;
}

bool EventQueue::look_at_descriptors() {
    struct Asked { uint64_t ident; int16_t filter; Look look; };
    std::vector<Asked> asked;
    {
        std::lock_guard lock(guard_);
        if (!descriptors_) return false;
        for (const auto& e : events_) if (about_descriptor(e->filter)) asked.push_back({e->ident, e->filter, {}});
    }
    for (Asked& a : asked) a.look = look_at(int32_t(a.ident), a.filter == kFilterWrite);                 // a queue may be one of them: no lock of this one
    std::lock_guard lock(guard_);
    for (const Asked& a : asked) {
        Event* const e = find(a.ident, a.filter);
        if (!e) continue;
        if (a.look.error || a.look.object != e->object) { drop(*e); continue; }                         // closed, and with it goes the event
        e->holds = a.look.ready;
        e->ended = a.look.ended;
        e->data = a.look.bytes;
        if (e->holds) activate(*e);
    }
    return true;
}

int32_t EventQueue::wait_for(KernelEvent* out, int32_t room, int64_t deadline) {
    Pthread& t = self();
    for (;;) {
        checkpoint(t);
        const bool descriptors = look_at_descriptors();
        Waiter w(t);
        int64_t until;
        {
            std::lock_guard lock(guard_);
            if (closed_) return -kEBADF;
            const int64_t now = nue_time_ns();
            run_timers(now);
            if (const int32_t n = out ? collect(out, room) : int32_t(any_ready())) return n;
            if (now >= deadline) return 0;
            until = std::min(deadline, next_timer());
            if (descriptors) until = std::min(until, now + kLookAgain);
            waiters_.push(w);
        }
        LeaveQueue leave(guard_, waiters_, w);
        park(w, until);
    }
}

void EventQueue::close() {
    std::lock_guard lock(guard_);
    closed_ = true;
    ready_.clear();
    events_.clear();
    descriptors_ = 0;
    wake_all(waiters_);
}

}  // namespace nue::legacy::ps4::system::sync
