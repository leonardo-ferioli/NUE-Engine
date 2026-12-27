// Guest time, counted by the guest's own code. The recompiler charges each piece of code its cost (checkpoints), the clock turns the count into a time in cycles of the main
// processor, and everything that happens "later" on the console (a vertical blank, the end of a transfer, a timer) is an Event on it. Two runs of the same program with the same
// input are therefore the same run, and a test does not wait. Holding the guest back to real time is one more event: the one of the vertical blank waits for the host.
//
//   Clock clock;                 ctx.slice = &clock.slice();
//   Event blank([&](uint64_t when) { bus.raise(0); clock.at(blank, when + kFrame); });
//   clock.at(blank, kFrame);
//   ... Host::checkpoint: clock.service();
#pragma once

#include "nue_legacy/mips/context.hpp"

#include <functional>
#include <utility>
#include <vector>

namespace nue::legacy::mips {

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
    Clock() { open(); }
    Clock(const Clock&) = delete;
    Clock& operator=(const Clock&) = delete;

    Slice& slice() { return slice_; }
    uint64_t now() const { return uint64_t(int64_t(slice_.end) - slice_.left); }
    void spend(uint64_t cycles) { slice_.left -= int64_t(cycles); }                  // time that passes outside recompiled code
    // The running code comes to its next checkpoint at once, and the time stays the same: an interrupt can be taken now, a more urgent thread is ready. Without this it would wait for the next event.
    void attention() { slice_.end = now(); slice_.left = 0; }

    void at(Event& event, uint64_t when);                                            // arms it, or moves it
    void after(Event& event, uint64_t cycles) { at(event, now() + cycles); }
    void cancel(Event& event);
    uint64_t next() const;                                                           // when the first event is due; UINT64_MAX when there is none

    // Runs every event whose time has come, in order of time (and of arming), and opens the next slice. Events run on the guest's thread.
    void service();
    // Nothing can run before the next event (every guest thread waits): moves the time to it and runs it. False when there is no event: the program is stuck.
    bool skip();

private:
    void open();
    Slice slice_;
    std::vector<Event*> events_;                                                     // sorted by time, then by order of arming
    uint64_t order_ = 0;
};

}  // namespace nue::legacy::mips
