// A clock that does not drift. The machines that run this are shared: a check of time has a few tries, a check of order has none.
#include "nue_legacy/host_sound/output.hpp"
#include "nue_test.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <thread>

using namespace nue::legacy::host_sound;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

namespace {
double since(Clock::time_point start) { return std::chrono::duration<double, std::milli>(Clock::now() - start).count(); }
template <class Try> bool one_of_ten(Try&& attempt) {
    for (int i = 0; i < 10; ++i) if (attempt()) return true;
    return false;
}
// Ticks and the milliseconds they took, looked at together.
struct Count { int ticks; double time; };
Count count(const std::atomic<int>& ticks, Clock::time_point start) { const double before = since(start); const int n = ticks; return {n, (before + since(start)) / 2}; }
}  // namespace

TEST_CASE(right_within_one) {
    for (const uint64_t period : {3000000u, 5333333u}) {
        CHECK(one_of_ten([&] {
            std::atomic<int> ticks{0};
            const auto start = Clock::now();
            const auto ticker = Ticker::start(period, [&] { ++ticks; });
            std::this_thread::sleep_for(milliseconds(300));
            const Count c = count(ticks, start);
            const bool right = std::fabs(c.ticks - c.time * 1e6 / double(period)) <= 1.5;            // one, and where between two ticks it was looked at
            if (!right) std::printf("  %d ticks in %.2f ms\n", c.ticks, c.time);
            return right;
        }));
    }
}

TEST_CASE(a_slow_one_is_caught_up) {
    CHECK(one_of_ten([] {
        std::atomic<int> ticks{0};
        const auto start = Clock::now();
        const auto ticker = Ticker::start(4000000, [&] { if (++ticks == 5) std::this_thread::sleep_for(milliseconds(60)); });
        std::this_thread::sleep_for(milliseconds(50));
        const int held = ticks;
        std::this_thread::sleep_for(milliseconds(150));
        const Count c = count(ticks, start);
        const bool right = held == 5 && std::fabs(c.ticks - c.time / 4) <= 1.5;
        if (!right) std::printf("  %d while it was held, %d ticks in %.2f ms\n", held, c.ticks, c.time);
        return right;
    }));
}

// Held for 300 ms: 100 of them are caught up, 200 are gone.
TEST_CASE(what_is_too_late_is_left_out) {
    CHECK(one_of_ten([] {
        std::atomic<int> ticks{0};
        const auto start = Clock::now();
        const auto ticker = Ticker::start(4000000, [&] { if (++ticks == 5) std::this_thread::sleep_for(milliseconds(300)); });
        std::this_thread::sleep_for(milliseconds(500));
        const Count c = count(ticks, start);
        const bool right = std::fabs(c.ticks - (c.time - 200) / 4) <= 3;
        if (!right) std::printf("  %d ticks in %.2f ms\n", c.ticks, c.time);
        return right;
    }));
}

TEST_CASE(ends) {
    auto start = Clock::now();
    auto ticker = Ticker::start(3600000000000u, [] {});     // an hour
    std::this_thread::sleep_for(milliseconds(20));
    ticker.reset();
    CHECK(since(start) < 5000);
    CHECK(Ticker::start(UINT64_MAX, [] {}) != nullptr);     // no overflow that would make it tick at once
    // The end waits for a tick that is at work, and none comes after it.
    for (int i = 0; i < 20; ++i) {
        std::atomic<bool> inside{false};
        std::atomic<int> ticks{0};
        ticker = Ticker::start(1000000, [&] { inside = true; std::this_thread::sleep_for(milliseconds(2)); ++ticks; inside = false; });
        while (!inside) std::this_thread::yield();
        ticker.reset();
        CHECK(!inside);
        const int n = ticks;
        std::this_thread::sleep_for(milliseconds(3));
        CHECK_EQ(ticks.load(), n);
    }
}

TEST_CASE(no_tick_before_its_time) {
    const auto start = Clock::now();
    std::atomic<int> ticks{0}, early{0};
    const auto ticker = Ticker::start(2000000, [&] { if (since(start) < 2.0 * ++ticks) ++early; });
    std::this_thread::sleep_for(milliseconds(200));
    CHECK_EQ(early.load(), 0);
    CHECK(ticks > 0);
}

TEST_CASE(wrong) {
    CHECK(Ticker::start(0, [] {}) == nullptr);
    CHECK(Ticker::start(1000000, nullptr) == nullptr);
}

TEST_MAIN_BEGIN
RUN(right_within_one);
RUN(a_slow_one_is_caught_up);
RUN(what_is_too_late_is_left_out);
RUN(ends);
RUN(no_tick_before_its_time);
RUN(wrong);
TEST_MAIN_END
