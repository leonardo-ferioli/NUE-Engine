// The guest's clock: the events that wait, and the two ways in which time passes.
#pragma once
#include "nue_legacy/dol/bridge/bus.hpp"

#include <atomic>
#include <map>
#include <mutex>
#include <utility>

namespace nue::legacy::dol::bridge {

// Events in the order of their time, and those of one time in the order in which they came. From any thread.
class Events {
public:
    static constexpr uint64_t kNever = ~uint64_t(0);
    Clock::Event add(uint64_t time, std::function<void()> action);
    void remove(Clock::Event event);
    uint64_t next() const { return next_.load(std::memory_order_acquire); }
    bool take(uint64_t until, uint64_t& time, std::function<void()>& action);       // the earliest one, when it is not later than `until`
private:
    void settle() { next_.store(waiting_.empty() ? kNever : waiting_.begin()->first.first, std::memory_order_release); }
    std::mutex mutex_;
    std::map<std::pair<uint64_t, Clock::Event>, std::function<void()>> waiting_;
    Clock::Event last_ = 0;
    std::atomic<uint64_t> next_{kNever};
};

// at(), cancel() and now() may be called from any thread. What follows belongs to the thread of the guest.
class GuestClock : public Clock {
public:
    explicit GuestClock(uint64_t rate) : rate_(rate) {}
    uint64_t rate() const final { return rate_; }
    Event at(uint64_t time, std::function<void()> action) final { return events_.add(time, std::move(action)); }
    void cancel(Event event) final { events_.remove(event); }

    virtual uint64_t read() { return now(); }                   // for mftb
    virtual void loop_edge() {}                                 // the guest has done its budget of backward branches
    virtual bool idle() = 0;                                    // lets some time pass, at most up to the next event. false: there is none to wait for
    bool due() const { return events_.next() <= horizon(); }
    void run_due();                                             // every event that is due, in order. An action never runs inside another one
protected:
    virtual uint64_t horizon() const { return now(); }          // up to where events are due
    virtual void reached(uint64_t) {}                           // the time of the event that runs next, and at the end the horizon
    uint64_t next() const { return events_.next(); }
private:
    uint64_t rate_;
    Events events_;
    bool running_ = false;
};

// The host's steady clock, scaled. Time stands still while nobody could look at it: a host that was suspended, a debugger's stop.
class RealClock final : public GuestClock {
public:
    explicit RealClock(uint64_t rate);
    uint64_t now() const override;
    bool idle() override;
private:
    mutable std::mutex mutex_;
    mutable int64_t seen_;                                      // nue_time_ns() of the last look
    mutable uint64_t passed_ = 0;                               // nanoseconds
};

// Time that only the guest's work and its waiting move, the same in every run.
class SteppedClock final : public GuestClock {
public:
    SteppedClock(uint64_t rate, uint64_t step) : GuestClock(rate), step_(step) {}
    uint64_t now() const override { return now_.load(std::memory_order_relaxed); }
    uint64_t read() override;
    void loop_edge() override { target_ += step_; }
    bool idle() override;
private:
    uint64_t horizon() const override { return target_; }
    void reached(uint64_t time) override { if (time > now()) now_.store(time, std::memory_order_relaxed); }
    uint64_t step_, target_ = 0;
    std::atomic<uint64_t> now_{0};                              // runs after target_, from event to event
    bool told_ = false;
};

}  // namespace nue::legacy::dol::bridge
