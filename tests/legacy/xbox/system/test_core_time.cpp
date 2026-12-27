// The variables that count time: against the clock and against each other.
#include "test_core.hpp"

using namespace core_test;

static uint64_t value(const KSystemTime& t) {
    CHECK_EQ(t.High1Time, t.High2Time);
    return uint64_t(uint32_t(t.High1Time)) << 32 | t.LowPart;
}
static uint32_t ticks(Console& c) { return c.word(c.variable("KeTickCount")); }
static uint64_t since_start(Console& c) { return value(*c.k.ptr<KSystemTime>(c.variable("KeInterruptTime"))); }
static uint64_t date(Console& c) { return value(*c.k.ptr<KSystemTime>(c.variable("KeSystemTime"))); }

static uint64_t t_start;
static uint32_t sleeper(X86Context& ctx, uint32_t) {
    Console& c = *t_console;
    Processor& cpu = c.bridge.processor();
    CHECK(ticks(c) == 0 && since_start(c) == 0 && date(c) == t_start);
    // Sleeping
    cpu.block(1'000'000'000);
    CHECK_EQ(ticks(c), 1000u);
    CHECK_EQ(since_start(c), 10'000'000ull);
    CHECK_EQ(date(c), t_start + 10'000'000);
    // Between two milliseconds nothing changes
    cpu.block(1'000'700'000);
    CHECK_EQ(ticks(c), 1000u);
    CHECK_EQ(since_start(c), 10'000'000ull);
    CHECK(c.k.interrupt_time() == 10'007'000);
    // Computing: a loop of the title is all that happens
    const uint32_t before = ticks(c);
    uint32_t seen = 0, last = before;
    while (cpu.now() < 1'100'000'000) {
        cpu.safe_point(ctx);
        const uint32_t now = ticks(c);
        CHECK(now == last || now == last + 1);
        if (now != last) ++seen;
        last = now;
        CHECK(since_start(c) == uint64_t(now) * 10'000 && date(c) - t_start == since_start(c));
        CHECK(cpu.now() / 1'000'000 == now);
    }
    CHECK_EQ(seen, 100u);
    // With interrupts held back the clock goes on, because it is not one of the title's
    cpu.raise_irql(kHighLevel);
    while (cpu.now() < 1'110'000'000) cpu.safe_point(ctx);
    CHECK_EQ(ticks(c), 1110u);
    cpu.lower_irql(kPassiveLevel);
    cpu.end_run(5);
    return 0;
}
TEST_CASE(a_second) {
    Running c;
    CHECK_EQ(c.word(c.variable("KeTimeIncrement")), 10'000u);
    t_start = c.k.system_time();
    // 9 September 2001, 01:46:40: the date a run on a stepped clock begins with
    CHECK_EQ(t_start, 126'444'736'000'000'000ull);
    CHECK_EQ(c.run<&sleeper>(), 5);
}

static uint32_t for_ever(X86Context&, uint32_t) { t_console->bridge.processor().block(); return 0; }
TEST_CASE(nobody_wakes) {
    Running c;
    CHECK_EQ(c.run<&for_ever>(), -1);
    CHECK(c.fault.find("nothing is left that could wake one") != std::string::npos);
}
// Somebody who asks for a time keeps the run alive, however seldom it is.
static uint32_t patient(X86Context&, uint32_t) {
    for (int n = 0; n < 2; ++n) t_console->bridge.processor().block(t_console->clock.now() + 20ull * 60 * 1'000'000'000);
    return 0;
}
TEST_CASE(long_waits) {
    Running c;
    CHECK_EQ(c.run<&patient>(), 0);
    CHECK_EQ(ticks(c), 40u * 60 * 1000);
}

// On the clock of the host nothing is exact, but nothing goes backwards and nothing falls behind.
static uint32_t real(X86Context& ctx, uint32_t) {
    Bridge& b = Bridge::of(ctx);
    Kernel& k = Kernel::of(ctx);
    const uint32_t first = *k.variable<uint32_t>(156);
    uint32_t last = first;
    const uint64_t end = b.processor().now() + 300'000'000;
    while (b.processor().now() < end) {
        if (ctx.pending.load()) b.processor().safe_point(ctx);
        const uint32_t now = *k.variable<uint32_t>(156);
        CHECK(now >= last);
        last = now;
    }
    CHECK(last - first >= 100 && last - first <= 400);
    return 0;
}
TEST_CASE(host_time) {
    Bridge bridge;
    System system{bridge};
    CHECK_EQ(bridge.run_from(bridge.exports().callback(&x86::host_function<&real>, "real")), 0);
}

TEST_MAIN_BEGIN
    RUN(a_second);
    RUN(nobody_wakes);
    RUN(long_waits);
    RUN(host_time);
TEST_MAIN_END
