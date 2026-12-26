// The console's time, in nanoseconds since it started. Every counter the game can read is derived from it.
#pragma once
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace nue::legacy::xbox {

inline constexpr uint64_t kForever = ~0ull;

class Clock {
public:
    virtual ~Clock() = default;
    virtual uint64_t now() = 0;                             // any thread
    // Nothing to run: sleeps until `until`, or until `changed` is notified. `lock` is held at entry and at return.
    virtual void wait(std::unique_lock<std::mutex>& lock, std::condition_variable& changed, uint64_t until) = 0;
    // True: time passes only through step() and wait(), so a run gives the same result every time. The processor then takes a step at each backward branch of the guest.
    virtual bool stepped() const { return false; }
    virtual void step() {}
};

class HostClock final : public Clock {
public:
    HostClock();
    uint64_t now() override;
    void wait(std::unique_lock<std::mutex>& lock, std::condition_variable& changed, uint64_t until) override;
private:
    uint64_t start_;
};

// For tests: a wait takes no time, a backward branch `step_ns`.
class StepClock final : public Clock {
public:
    explicit StepClock(uint64_t step_ns = 1000) : step_ns_(step_ns) {}
    uint64_t now() override;
    void wait(std::unique_lock<std::mutex>& lock, std::condition_variable& changed, uint64_t until) override;
    bool stepped() const override { return true; }
    void step() override;
private:
    std::mutex mutex_;
    uint64_t now_ = 0, step_ns_;
};

}  // namespace nue::legacy::xbox
