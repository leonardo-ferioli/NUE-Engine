// Timers of the title's own memory, to the exact time: relative, absolute, periodic, with a DPC, under a raised level. And the functions that tell the time.
#include "test_threads.hpp"

using namespace threads_test;

static uint64_t t_begin;
static std::string t_times;                                 // in microseconds after t_begin, when the DPC ran
static uint32_t t_timer, t_dpc, t_event;
static void rings(X86Context&, uint32_t object, uint32_t context, uint32_t low, uint32_t high) {
    CHECK(object == t_dpc && context == 5 && cpu().irql() == 2);
    CHECK_EQ(uint64_t(high) << 32 | low, k().system_time());
    t_times += std::to_string((now() - t_begin) / 1000) + ' ';
    t_trace += 'D';
}
static void prepare(X86Context& ctx, uint32_t type) {
    t_timer = c().memory(sizeof(KTimer));
    t_dpc = c().memory(sizeof(KDpc));
    call(ctx, "KeInitializeTimerEx", {t_timer, type});
    call(ctx, "KeInitializeDpc", {t_dpc, c().routine<&rings>(), 5});
    t_times.clear();
    t_begin = now();
}
static uint32_t set_timer(X86Context& ctx, int64_t due, uint32_t period = 0) { return call(ctx, "KeSetTimerEx", {t_timer, uint32_t(due), uint32_t(uint64_t(due) >> 32), period, t_dpc}); }
static int64_t after_us(int64_t microseconds) { return -microseconds * 10; }
static bool rang(const char* expected) {
    if (t_times == expected) return true;
    std::printf("  it rang at %s\n", t_times.c_str());
    return false;
}

static uint32_t once(X86Context& ctx, uint32_t) {
    prepare(ctx, 0);
    const KTimer& t = *k().ptr<KTimer>(t_timer);
    CHECK_EQ(set_timer(ctx, after_us(2500)), 0u);
    CHECK(t.Header.Inserted == 1 && t.Header.Absolute == 0 && t.Header.SignalState == 0 && t.Dpc == t_dpc && t.Period == 0);
    CHECK_EQ(uint64_t(t.DueTimeHigh) << 32 | t.DueTimeLow, k().interrupt_time() + 25'000);
    sleep_us(ctx, 3000);
    CHECK(rang("2500 ") && t.Header.SignalState == 1 && t.Header.Inserted == 0);
    CHECK_EQ(wait_for(ctx, t_timer), 0u);
    CHECK_EQ(t.Header.SignalState, 1);                      // a notification timer stays
    // Set again while it runs: only the last time counts.
    CHECK_EQ(set_timer(ctx, after_us(1000)), 0u);
    CHECK_EQ(set_timer(ctx, after_us(2000)), 1u);
    CHECK_EQ(t.Header.SignalState, 0);
    sleep_us(ctx, 3000);
    CHECK(rang("2500 5000 "));
    // Cancelled
    CHECK(set_timer(ctx, after_us(1000)) == 0 && call(ctx, "KeCancelTimer", {t_timer}) == 1 && call(ctx, "KeCancelTimer", {t_timer}) == 0);
    sleep_us(ctx, 3000);
    CHECK(rang("2500 5000 ") && t.Header.SignalState == 0);
    // A date, one that is over, and no time at all: the last two before the call returns
    CHECK_EQ(set_timer(ctx, int64_t(k().system_time() + 15'000)), 0u);
    CHECK_EQ(t.Header.Absolute, 1);
    sleep_us(ctx, 3000);
    CHECK(rang("2500 5000 10500 "));
    CHECK(set_timer(ctx, int64_t(k().system_time() - 1)) == 0 && t.Header.SignalState == 1 && rang("2500 5000 10500 12000 "));
    CHECK(set_timer(ctx, 0) == 0 && rang("2500 5000 10500 12000 12000 "));
    // Never
    CHECK(set_timer(ctx, int64_t(uint64_t(1) << 63)) == 0 && t.Header.Inserted == 1);
    sleep_us(ctx, 1000);
    CHECK_EQ(call(ctx, "KeCancelTimer", {t_timer}), 1u);
    // The short function, without a DPC
    const int64_t due = after_us(500);
    CHECK_EQ(call(ctx, "KeSetTimer", {t_timer, uint32_t(due), uint32_t(uint64_t(due) >> 32), 0}), 0u);
    const uint64_t begin = now();
    CHECK_EQ(wait_for(ctx, t_timer), 0u);
    CHECK_EQ(now(), begin + 500'000);
    return 0;
}
TEST_CASE(one_time) { CHECK_EQ(stage<&once>(), 0); }

static uint32_t again(X86Context& ctx, uint32_t) {
    prepare(ctx, 1);
    CHECK_EQ(set_timer(ctx, after_us(1000), 2), 0u);
    sleep_us(ctx, 6000);
    CHECK(rang("1000 3000 5000 "));
    CHECK_EQ(wait_for(ctx, t_timer), 0u);                   // it was due while nobody waited
    CHECK_EQ(wait_for(ctx, t_timer), 0u);                   // and now takes the next time
    CHECK_EQ(now(), t_begin + 7'000'000);
    // A title that holds it back for long: one time, late, and from there on as before.
    call(ctx, "KfRaiseIrql", {2});
    call(ctx, "KeStallExecutionProcessor", {8000});
    CHECK(rang("1000 3000 5000 7000 "));
    call(ctx, "KfLowerIrql", {0});
    CHECK(rang("1000 3000 5000 7000 15000 "));
    sleep_us(ctx, 3000);
    CHECK(rang("1000 3000 5000 7000 15000 17000 "));
    CHECK_EQ(call(ctx, "KeCancelTimer", {t_timer}), 1u);
    sleep_us(ctx, 3000);
    CHECK(rang("1000 3000 5000 7000 15000 17000 "));
    // Made anew while it runs: the old one is gone.
    set_timer(ctx, after_us(1000), 2);
    call(ctx, "KeInitializeTimerEx", {t_timer, 0});
    sleep_us(ctx, 3000);
    CHECK_EQ(state(t_timer), 0);
    return 0;
}
TEST_CASE(periodic) { CHECK_EQ(stage<&again>(), 0); }

// The DPC sets an event; the thread that waits for it runs at that very time.
static void sets_event(X86Context& ctx, uint32_t, uint32_t object, uint32_t, uint32_t) { t_trace += 'D'; call(ctx, "KeSetEvent", {object, 0, 0}); }
static uint32_t worker(X86Context& ctx, uint32_t) {
    for (int n = 1; n <= 3; ++n) {
        CHECK_EQ(wait_for(ctx, t_event), 0u);
        CHECK_EQ(now(), t_begin + uint64_t(n) * 4'000'000);
        t_trace += 'w';
    }
    return 0;
}
static uint32_t frames(X86Context& ctx, uint32_t) {
    prepare(ctx, 1);
    t_event = event(ctx, 1);
    call(ctx, "KeInitializeDpc", {t_dpc, c().routine<&sets_event>(), t_event});
    start<&worker>(0, 10);
    set_timer(ctx, after_us(4000), 4);
    while (now() < t_begin + 13'000'000) cpu().safe_point(ctx);     // the title computes meanwhile
    call(ctx, "KeCancelTimer", {t_timer});
    return 0;
}
TEST_CASE(dpc_and_event) {
    CHECK_EQ(stage<&frames>(), 0);
    CHECK(traced("DwDwDw"));
}

// At level 2 time passes, but no timer is signaled and no wait runs out.
static uint32_t with_a_limit(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_for(ctx, t_event, in_us(1000)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), t_begin + 3'000'000);
    t_trace += 'T';
    return 0;
}
static uint32_t held(X86Context& ctx, uint32_t) {
    prepare(ctx, 0);
    t_event = event(ctx, 1);
    start<&with_a_limit>(0, 12);
    cpu().reschedule();
    set_timer(ctx, after_us(2000));
    call(ctx, "KfRaiseIrql", {2});
    call(ctx, "KeStallExecutionProcessor", {3000});
    CHECK(now() == t_begin + 3'000'000 && state(t_timer) == 0);
    t_trace += '-';
    call(ctx, "KfLowerIrql", {1});                          // enough for both
    t_trace += '.';
    CHECK_EQ(state(t_timer), 1);
    return 0;
}
TEST_CASE(held_by_the_level) {
    CHECK_EQ(stage<&held>(), 0);
    CHECK(traced("-DT."));
}

static uint32_t clocks(X86Context& ctx, uint32_t) {
    const auto wide = [&](const char* name) { const uint32_t low = call(ctx, name); return uint64_t(ctx.edx.u32) << 32 | low; };
    sleep_us(ctx, 7'500'000);                               // more than fits in 32 bits of nanoseconds
    CHECK_EQ(wide("KeQueryInterruptTime"), 75'000'000ull);
    CHECK_EQ(wide("KeQueryPerformanceFrequency"), 3'375'000ull);
    CHECK_EQ(wide("KeQueryPerformanceCounter"), 25'312'500ull);
    const uint32_t at = date(0);
    call(ctx, "KeQuerySystemTime", {at});
    CHECK_EQ(*k().ptr<uint64_t>(at), 126'444'736'075'000'000ull);
    const uint64_t begin = now();
    call(ctx, "KeStallExecutionProcessor", {50});
    CHECK_EQ(now(), begin + 50'000);
    return 0;
}
TEST_CASE(what_time_it_is) { CHECK_EQ(stage<&clocks>(), 0); }

TEST_MAIN_BEGIN
    RUN(one_time);
    RUN(periodic);
    RUN(dpc_and_event);
    RUN(held_by_the_level);
    RUN(what_time_it_is);
TEST_MAIN_END
