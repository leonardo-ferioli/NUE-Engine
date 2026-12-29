// A thread that calls at absolute times, so that what one call is late the next one is not.
#include "nue_legacy/host_sound/output.hpp"

#include "nue/core.h"
#include "nue/power.h"
#include "ticker/alarm.hpp"

#include <algorithm>
#include <chrono>
#include <system_error>
#include <thread>
#include <utility>

namespace nue::legacy::host_sound {
namespace {
using Clock = std::chrono::steady_clock;
constexpr std::chrono::nanoseconds kCatchUp = std::chrono::milliseconds(100), kLongest = std::chrono::hours(24);

class ThreadTicker final : public Ticker {
public:
    ThreadTicker(std::chrono::nanoseconds period, std::function<void()> tick) : period_(period), tick_(std::move(tick)), thread_([this] { run(); }) {}
    ~ThreadTicker() override { alarm_.end(); thread_.join(); }
private:
    void run() {
        auto next = Clock::now() + period_;
        nue_thread_set_current_name("nue ticker");
        nue_thread_set_priority(nullptr, NUE_THREAD_PRIORITY_HIGH);          // if the system lets it: what it calls makes sound
        while (alarm_.wait_until(next)) {
            tick_();
            next += period_;
            // The machine slept, or the console was stopped by a debugger: leave out whole ticks, the others stay where they were.
            const auto late = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - next);
            if (late > kCatchUp) next += ((late - kCatchUp) / period_ + 1) * period_;
        }
    }
    const std::chrono::nanoseconds period_;
    const std::function<void()> tick_;
    Alarm alarm_;
    std::thread thread_;                                    // last: it uses the rest
};
}  // namespace

std::unique_ptr<Ticker> Ticker::start(uint64_t nanoseconds, std::function<void()> tick) {
    if (!nanoseconds || !tick) return nullptr;
    const auto period = std::chrono::nanoseconds(int64_t(std::min(nanoseconds, uint64_t(kLongest.count()))));
    try {
        return std::make_unique<ThreadTicker>(period, std::move(tick));
    } catch (const std::system_error& e) {
        NUE_LOGE("host_sound", "no thread for a clock: %s", e.what());
        return nullptr;
    }
}

}  // namespace nue::legacy::host_sound
