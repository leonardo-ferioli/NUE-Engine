// A signal from whoever sends it to the handler that runs for it on its own thread.
#include "exceptions/frame.hpp"

#include <string>

namespace nue::legacy::ps4::system::exceptions {
namespace {

bool nothing_by_default(int32_t s) { return s == kSigUrgent || s == kSigContinue || s == kSigChild || s == kSigIo || s == kSigWindow || s == kSigInfo; }

// Takes the next signal out of those that wait for the thread. False: none, or none that the thread lets through. A signal nobody wants to hear of is gone with a zero in `d`.
bool take(Pthread& t, Delivery& d) {
    State& all = state();
    std::lock_guard lock(all.mutex);
    ThreadSignals& mine = all.of(t);
    SignalSet ready = mine.pending;
    ready.remove(mine.blocked);
    ready.remove(mine.awaited);
    const int32_t signal = ready.first();
    if (!signal) return false;
    d = {};
    d.arrival = mine.arrivals[signal];
    mine.arrivals.erase(signal);
    mine.pending.remove(signal);
    Handling& handling = all.handlings[signal];
    if (handling.action.handler == kIgnore || (handling.action.handler == kDefault && nothing_by_default(signal))) return true;
    d.signal = signal;
    d.handling = handling;
    if (handling.action.handler == kDefault) return true;
    if (handling.action.flags & kOnce) handling = {};
    d.blocked = mine.blocked;
    d.stack = mine.stack;
    d.own_stack = (d.handling.action.flags & kOnStack) && !(mine.stack.flags & kNoStack) && mine.stack.bytes && !mine.on_stack;
    if (d.own_stack) mine.on_stack = true;
    mine.blocked.add(without_the_two(d.handling.action.mask));
    if (!(d.handling.action.flags & kNotBlocked)) mine.blocked.add(signal);
    ++mine.handled;
    return true;
}

// The thread is off the stack of its handlers however the handler ends: it returns, jumps out of it, or ends the thread.
struct OffStack {
    Pthread& thread;
    bool used;
    ~OffStack() {
        if (!used) return;
        State& all = state();
        std::lock_guard lock(all.mutex);
        all.of(thread).on_stack = false;
    }
};

}  // namespace

ThreadSignals& State::of(Pthread& t) {
    ThreadSignals& s = threads[&t];
    if (s.thread != t.id) { s = {}; s.thread = t.id; }
    return s;
}
State& state() { static auto* s = new State; return *s; }

void send(Pthread& t, int32_t signal, const Arrival& arrival) {
    {
        State& all = state();
        std::lock_guard lock(all.mutex);
        ThreadSignals& its = all.of(t);
        its.pending.add(signal);
        its.arrivals[signal] = arrival;
        if (its.blocked.has(signal) && !its.awaited.has(signal)) return;
    }
    t.pending_signal.fetch_or(signal < 32 ? 1u << signal : 1u);             // only that there is something: `pending` says what
    interrupt(t);
}

void deliver_pending(Pthread& t) {
    Delivery d;
    while (take(t, d)) {
        if (!d.signal) continue;
        if (d.handling.action.handler == kDefault)
            x64::fatal("signal %d ends the title: nothing handles it (sent to thread \"%s\")", d.signal, t.name.c_str());
        const OffStack off{t, d.own_stack};
        const SignalSet blocked = run_handler(current(), d);
        State& all = state();
        std::lock_guard lock(all.mutex);
        all.of(t).blocked = blocked;
    }
}

}  // namespace nue::legacy::ps4::system::exceptions
