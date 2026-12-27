// Guest time, counted by the guest's own code. The recompiler charges each piece of code its cost to a counter in the processor's context; everything that happens "later" on the console (a vertical blank,
// the end of a transfer, a timer) is an Event on this clock. Two runs of the same program with the same input are therefore the same run, and a test does not wait. Holding the guest back to real time is one
// more event: the one of the vertical blank waits for the host.
//
//   Clock clock;                                    clock.follow(&ctx.cycles, &ctx.yield_at);       the running processor
//   Event blank([&](uint64_t when) { bus.raise(kVBlank); clock.at(blank, when + kFrame); });
//   clock.at(blank, kFrame);
//   ... when the code comes back because its deadline passed: clock.service();
//
// The unit is the console's own: cycles of the processor (Saturn, Dreamcast), ticks of 2^23 Hz (Game Boy).
#pragma once

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace nue::legacy::machine {

class Clock;

// Something that happens once at a time. It may arm itself again. It must not outlive the clock it is armed on, nor be destroyed while it is armed (cancel it).
class Event {
public:
    explicit Event(std::function<void(uint64_t when)> action) : action_(std::move(action)) {}
    Event(const Event&) = delete;
    Event& operator=(const Event&) = delete;
    bool armed() const { return armed_; }
    uint64_t when() const { return when_; }
private:
    friend class Clock;
    std::function<void(uint64_t)> action_;
    uint64_t when_ = 0, order_ = 0;
    bool armed_ = false;
};

class Clock {
public:
    Clock() = default;
    Clock(const Clock&) = delete;
    Clock& operator=(const Clock&) = delete;

    // The processor that runs now: the time it has reached, and the time at which its code comes back to the run loop, both fields of its context. Without one the clock has fields of its own, which is how a
    // device is tested alone. A console with two processors calls this at every change of turns.
    void follow(uint64_t* now, uint64_t* deadline);

    // Never goes back, also when the processor whose turn it is now is behind the other one.
    uint64_t now() const { return *now_ > floor_ ? *now_ : floor_; }
    void spend(uint64_t ticks) { *now_ += ticks; }                                   // time that passes outside recompiled code
    // The running code comes back at its next checkpoint instead of at the next event: an interrupt can be taken now, a bank was switched.
    void attention() { *deadline_ = 0; }

    void at(Event& event, uint64_t when);                                            // arms it, or moves it. The running code comes back in time for it
    void after(Event& event, uint64_t ticks) { at(event, now() + ticks); }
    void cancel(Event& event);
    uint64_t next() const;                                                           // when the first event is due; UINT64_MAX when there is none

    // Runs every event whose time has come, in order of time (and of arming), and makes the first of the others the deadline (2^30 ticks from now when there is none). Returns that time.
    uint64_t service();
    // Nothing can run before the next event: moves the time to it and runs it. False when there is no event: the program is stuck.
    bool skip();

private:
    uint64_t own_now_ = 0, own_deadline_ = 0;
    uint64_t* now_ = &own_now_;
    uint64_t* deadline_ = &own_deadline_;
    uint64_t floor_ = 0;
    std::vector<Event*> events_;                                                     // sorted by time, then by order of arming
    uint64_t order_ = 0;
};

}  // namespace nue::legacy::machine
