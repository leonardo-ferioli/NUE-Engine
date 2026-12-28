// Timers with a handle, which call an APC of the thread that set them, and what a new date does to waits and timers.
#include "test_threads.hpp"

using namespace threads_test;

static uint32_t t_out;                                      // 16 bytes for results
static uint32_t& out(unsigned n = 0) { return c().word(t_out + 4 * n); }
static uint32_t new_timer(X86Context& ctx, uint32_t type) {
    CHECK_EQ(call(ctx, "NtCreateTimer", {t_out, 0, type}), 0u);
    return out();
}
static uint32_t set(X86Context& ctx, uint32_t handle, uint32_t due, uint32_t routine = 0, uint32_t context = 0, uint32_t period = 0, uint32_t mode = 1) {
    return call(ctx, "NtSetTimerEx", {handle, due, routine, mode, context, 0, period, t_out});
}
static int64_t remaining(X86Context& ctx, uint32_t handle) {
    CHECK_EQ(call(ctx, "NtQueryTimer", {handle, t_out}), 0u);
    return *k().ptr<int64_t>(t_out);
}

static uint32_t by_handle(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    const uint32_t h = new_timer(ctx, 1);
    CHECK_EQ(call(ctx, "NtCreateTimer", {t_out, 0, 2}), uint32_t(kStatusInvalidParameter));
    CHECK(set(ctx, h, in_us(2000)) == 0 && (out() & 0xFF) == 0);
    sleep_us(ctx, 500);
    CHECK(remaining(ctx, h) == 15'000 && (out(2) & 0xFF) == 0);
    uint64_t begin = now();
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {h, 0, 0}), 0u);
    CHECK_EQ(now(), begin + 1'500'000);
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {h, 0, in_us(10)}), uint32_t(kStatusTimeout));
    CHECK_EQ(set(ctx, h, in_us(100)), 0u);
    sleep_us(ctx, 200);
    CHECK(remaining(ctx, h) == -1000 && (out(2) & 0xFF) == 1);
    CHECK(set(ctx, h, in_us(100)) == 0 && (out() & 0xFF) == 1);                         // the state before
    CHECK(call(ctx, "NtCancelTimer", {h, t_out}) == 0 && (out() & 0xFF) == 0);
    sleep_us(ctx, 200);
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {h, 0, in_us(0)}), uint32_t(kStatusTimeout));
    CHECK_EQ(set(ctx, h, in_us(100), 0, 0, 0xFFFFFFFF), uint32_t(kStatusInvalidParameter));             // a period below 0
    CHECK_EQ(call(ctx, "NtSetTimerEx", {h, in_us(100), 0, 0, 0, 1, 0, 0}), 0x40000025u);                // to wake a console that sleeps: it does not, and the timer is set
    begin = now();
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {h, 0, 0}), 0u);
    CHECK_EQ(now(), begin + 100'000);
    CHECK_EQ(set(ctx, 0x7770, in_us(1)), uint32_t(kStatusInvalidHandle));
    return 0;
}
TEST_CASE(timer_objects) { CHECK_EQ(stage<&by_handle>(), 0); }

static uint32_t t_calls;
static uint64_t t_expected;                                // the date at which the timer was due
static void rings(X86Context&, uint32_t context, uint32_t low, uint32_t high) {
    CHECK(context == 77 && (uint64_t(high) << 32 | low) == t_expected && cpu().irql() == 0);
    ++t_calls;
    t_trace += 'a';
}
static uint32_t t_left;
static uint32_t sets_and_ends(X86Context& ctx, uint32_t) { CHECK_EQ(set(ctx, t_left, in_us(1000), c().routine<&rings>(), 77, 1), 0u); return 0; }
static uint32_t with_apc(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    t_calls = 0;
    const uint32_t h = new_timer(ctx, 0);
    CHECK_EQ(set(ctx, h, in_us(1000), c().routine<&rings>(), 77, 2), 0u);
    const uint64_t begin = now(), first = k().system_time() + 10'000;
    for (uint32_t n = 0; n < 3; ++n) {
        t_expected = first + n * 20'000ull;
        CHECK_EQ(call(ctx, "KeDelayExecutionThread", {1, 1, in_us(100'000)}), uint32_t(kStatusUserApc));
        CHECK_EQ(now(), begin + 1'000'000 + n * 2'000'000ull);
        t_trace += '.';
    }
    // Times that nobody took are one call; and cancelling takes it back.
    sleep_us(ctx, 9000);
    t_expected = first + 3 * 20'000ull;
    CHECK_EQ(call(ctx, "KeDelayExecutionThread", {1, 1, in_us(0)}), uint32_t(kStatusUserApc));
    CHECK_EQ(t_calls, 4u);
    sleep_us(ctx, 3000);
    CHECK_EQ(call(ctx, "NtCancelTimer", {h, 0}), 0u);
    CHECK_EQ(call(ctx, "KeDelayExecutionThread", {1, 1, in_us(5000)}), 0u);
    CHECK_EQ(t_calls, 4u);
    // The thread that set it ends: nobody is left to call, and the timer stops.
    t_left = new_timer(ctx, 0);
    start<&sets_and_ends>();
    sleep_us(ctx, 5000);
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {t_left, 0, in_us(0)}), uint32_t(kStatusTimeout));
    // Its last handle goes while it runs.
    CHECK_EQ(set(ctx, h, in_us(1000), c().routine<&rings>(), 77, 1), 0u);
    CHECK_EQ(k().objects.close(h), kStatusSuccess);
    CHECK_EQ(call(ctx, "KeDelayExecutionThread", {1, 1, in_us(5000)}), 0u);
    CHECK_EQ(t_calls, 4u);
    return 0;
}
TEST_CASE(timer_with_an_apc) {
    CHECK_EQ(stage<&with_apc>(), 0);
    CHECK(traced("a.a.a.a"));
}

// ---------------------------------------------------------------------------------------------------- the date
constexpr uint64_t kHour = 36'000'000'000;                  // in 100 ns
static uint32_t t_event;
static uint64_t t_start;
static uint32_t until_a_date(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_for(ctx, t_event, date(t_start + kHour)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), 1'000'000u);
    t_trace += 'd';
    return 0;
}
static uint32_t for_a_while(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_for(ctx, t_event, in_us(10'000)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), 10'000'000u);
    t_trace += 'r';
    return 0;
}
static uint32_t new_date(X86Context& ctx, uint32_t) {
    t_out = c().memory(16);
    t_event = event(ctx, 1);
    t_start = k().system_time();
    start<&until_a_date>();
    start<&for_a_while>();
    const uint32_t h = new_timer(ctx, 0);
    CHECK_EQ(set(ctx, h, date(t_start + 2 * kHour)), 0u);
    sleep_us(ctx, 1000);
    CHECK_EQ(call(ctx, "NtSetSystemTime", {date(5), 0}), uint32_t(kStatusInvalidParameter));
    const uint32_t before = date(0);
    CHECK_EQ(call(ctx, "NtSetSystemTime", {date(t_start + 2 * kHour - 20'000), before}), 0u);
    CHECK_EQ(*k().ptr<uint64_t>(before), t_start + 10'000);
    const KSystemTime& shown = *k().ptr<KSystemTime>(c().variable("KeSystemTime"));
    CHECK_EQ(uint64_t(uint32_t(shown.High1Time)) << 32 | shown.LowPart, t_start + 2 * kHour - 20'000);
    turn();
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {h, 0, 0}), 0u);
    CHECK_EQ(now(), 3'000'000u);
    CHECK_EQ(k().system_time(), t_start + 2 * kHour);
    t_trace += 't';
    // And back: what waits for a date waits longer.
    CHECK_EQ(call(ctx, "NtSetSystemTime", {date(t_start), 0}), 0u);
    CHECK_EQ(wait_for(ctx, t_event, date(t_start + 10'000)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), 4'000'000u);
    return 0;
}
TEST_CASE(another_date) {
    CHECK_EQ(stage<&new_date>(), 0);
    CHECK(traced("d.tr"));
}

TEST_MAIN_BEGIN
    RUN(timer_objects);
    RUN(timer_with_an_apc);
    RUN(another_date);
TEST_MAIN_END
