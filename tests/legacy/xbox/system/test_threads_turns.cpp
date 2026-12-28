// Whose turn it is: priorities, slices, suspension.
#include "test_threads.hpp"
#include "ps/process.hpp"

using namespace threads_test;

static uint32_t t_event;
static uint32_t letter(X86Context&, uint32_t name) { t_trace += char(name); return 0; }
static uint32_t waiter(X86Context& ctx, uint32_t name) {
    const uint32_t s = wait_for(ctx, t_event);
    t_trace += s == 0 ? char(name) : '?';
    return 0;
}
static int32_t priority(X86Context& ctx, const char* function, uint32_t thread, int32_t value) { return int32_t(call(ctx, function, {thread, uint32_t(value)})); }

static uint32_t numbers(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 0);
    const uint32_t t = start<&waiter>('t').kthread, me = self();
    cpu().yield();
    CHECK_EQ(call(ctx, "KeGetCurrentThread"), me);
    const auto base = [&](int32_t increment) { return priority(ctx, "KeSetBasePriorityThread", t, increment); };
    const auto query = [&] { return int32_t(call(ctx, "KeQueryBasePriorityThread", {t})); };
    CHECK(base(2) == 0 && query() == 2 && block(t).Priority == 10 && block(t).BasePriority == 10);
    CHECK(priority(ctx, "KeSetPriorityThread", t, 12) == 10 && block(t).Priority == 12 && block(t).BasePriority == 10);
    CHECK(base(1) == 2 && block(t).Priority == 11 && block(t).BasePriority == 9);           // the distance stays
    CHECK(base(16) == 1 && query() == 16 && block(t).Priority == 15 && block(t).Saturation == 1);
    CHECK(base(-16) == 16 && query() == -16 && block(t).Priority == 1);
    CHECK(base(-15) == -16 && query() == -7 && block(t).Priority == 1);                     // no less than 1
    CHECK(base(0) == -7 && query() == 0 && block(t).Priority == 8 && block(t).Saturation == 0);
    // The process: every thread moves with it.
    const uint32_t process = ps::process(k());
    CHECK_EQ(base(1), 0);
    CHECK_EQ(priority(ctx, "KeSetPriorityProcess", process, 10), 8);
    CHECK(block(t).Priority == 11 && block(me).Priority == 10 && query() == 1 && cpu().current().priority == 10);
    CHECK_EQ(priority(ctx, "KeSetPriorityProcess", process, 8), 10);
    CHECK(block(t).Priority == 9 && block(me).Priority == 8);
    // Boosts are off, whoever asks for one.
    CHECK(call(ctx, "KeSetDisableBoostThread", {t, 1}) == 0 && call(ctx, "KeSetDisableBoostThread", {t, 0}) == 1 && block(t).DisableBoost == 0);
    call(ctx, "KeBoostPriorityThread", {t, 3});
    CHECK_EQ(block(t).Priority, 9);
    call(ctx, "KeSetEvent", {t_event, 3, 0});               // it is above this one, and runs now
    t_trace += '.';
    return 0;
}
TEST_CASE(priorities) {
    CHECK_EQ(stage<&numbers>(), 0);
    CHECK(traced("t."));
}

static uint32_t order(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 0);
    start<&waiter>('a', 9);
    start<&waiter>('b', 12);
    start<&waiter>('c', 9);
    start<&waiter>('d', 7);
    sleep_us(ctx, 1);
    CHECK(t_trace.empty());
    call(ctx, "KeSetEvent", {t_event, 0, 0});               // by priority, and then in the order they came
    t_trace += '.';
    const uint32_t x = start<&letter>('x').kthread;
    CHECK_EQ(priority(ctx, "KeSetPriorityThread", x, 9), 8);                                // runs at once
    t_trace += '.';
    const uint32_t y = start<&letter>('y', 9).kthread;      // ready, but nobody looked yet
    CHECK_EQ(priority(ctx, "KeSetPriorityThread", y, 6), 9);
    CHECK_EQ(priority(ctx, "KeSetPriorityThread", self(), 5), 8);                           // gives way: y, and before it d
    t_trace += '.';
    return 0;
}
TEST_CASE(who_runs_first) {
    CHECK_EQ(stage<&order>(), 0);
    CHECK(traced("bac.x.dy."));
}

// Two that compute share the processor, each for the time that the process says.
static uint64_t t_until;
static uint32_t computes(X86Context& ctx, uint32_t name) {
    while (now() < t_until) {
        if (t_trace.empty() || t_trace.back() != char(name)) t_trace += char(name);
        cpu().safe_point(ctx);
    }
    return 0;
}
static uint32_t slices(X86Context& ctx, uint32_t) {
    KProcess& p = *k().ptr<KProcess>(ps::process(k()));
    p.ThreadQuantum = 1 * kQuantumPerMillisecond;
    t_until = now() + 4'000'000;
    start<&computes>('x');
    start<&computes>('y');
    sleep_us(ctx, 5000);
    t_trace += '.';
    p.ThreadQuantum = 2 * kQuantumPerMillisecond;
    t_until = now() + 4'000'000;
    start<&computes>('x');
    start<&computes>('y');
    sleep_us(ctx, 5000);
    t_trace += '.';
    p.DisableQuantum = 1;                                   // from priority 16 on a thread then keeps the processor
    t_until = now() + 4'000'000;
    start<&computes>('x', 16);
    start<&computes>('y', 16);
    sleep_us(ctx, 5000);
    return 0;
}
TEST_CASE(slices_of_time) {
    CHECK_EQ(stage<&slices>(), 0);
    CHECK(traced("xyxy.xy.x"));
}

// ---------------------------------------------------------------------------------------------------- suspension
static uint32_t steps(X86Context&, uint32_t name) { for (int n = 0; n < 3; ++n) { t_trace += char(name); cpu().yield(); } return 0; }
static uint32_t stops_itself(X86Context& ctx, uint32_t) {
    t_trace += '(';
    CHECK_EQ(call(ctx, "KeSuspendThread", {self()}), 0u);
    t_trace += ')';
    return 0;
}
static uint32_t suspension(X86Context& ctx, uint32_t) {
    const uint32_t a = start<&steps>('a').kthread;
    turn();
    CHECK(call(ctx, "KeSuspendThread", {a}) == 0 && block(a).SuspendCount == 1 && block(a).State == 5);
    turn();
    CHECK(call(ctx, "KeSuspendThread", {a}) == 1 && call(ctx, "KeResumeThread", {a}) == 2);
    turn();
    CHECK(call(ctx, "KeResumeThread", {a}) == 1 && block(a).SuspendCount == 0);
    turn();
    turn();
    turn();
    const uint32_t s = start<&stops_itself>().kthread;
    turn();
    CHECK_EQ(call(ctx, "KeAlertResumeThread", {s}), 1u);
    turn();
    // As often as fits in the count.
    const uint32_t out = c().memory(8);
    CHECK_EQ(call(ctx, "PsCreateSystemThreadEx", {out, 0, 0, 0, 0, c().routine<&letter>(), 'z', 1, 0, 0}), 0u);
    const uint32_t handle = c().word(out);
    for (uint32_t n = 1; n < 0x7F; ++n) CHECK(call(ctx, "NtSuspendThread", {handle, out}) == 0 && c().word(out) == n);
    CHECK_EQ(call(ctx, "NtSuspendThread", {handle, out}), uint32_t(kStatusSuspendCountExceeded));
    for (uint32_t n = 0x7F; n > 0; --n) CHECK(call(ctx, "NtResumeThread", {handle, out}) == 0 && c().word(out) == n);
    CHECK(call(ctx, "NtResumeThread", {handle, out}) == 0 && c().word(out) == 0);
    turn();
    return 0;
}
TEST_CASE(suspended) {
    CHECK_EQ(stage<&suspension>(), 0);
    CHECK(traced("a...a.a..(.).z."));
}

// One that waits and is suspended takes nothing: the next one does. Its time goes on.
static uint32_t with_a_limit(X86Context& ctx, uint32_t) {
    t_trace += wait_for(ctx, t_event, in_us(1000)) == uint32_t(kStatusTimeout) ? 'T' : '?';
    return 0;
}
static uint32_t in_a_wait(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    const uint32_t p = start<&waiter>('p').kthread;
    start<&waiter>('q');
    cpu().yield();
    call(ctx, "KeSuspendThread", {p});
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    turn();
    call(ctx, "KeSetEvent", {t_event, 0, 0});               // for p, when it goes on
    turn();
    CHECK_EQ(state(t_event), 1);
    call(ctx, "KeResumeThread", {p});
    turn();
    CHECK_EQ(state(t_event), 0);
    const uint32_t l = start<&with_a_limit>().kthread;
    cpu().yield();
    call(ctx, "KeSuspendThread", {l});
    sleep_us(ctx, 2000);
    t_trace += '.';
    call(ctx, "KeResumeThread", {l});
    turn();
    return 0;
}
TEST_CASE(suspended_in_a_wait) {
    CHECK_EQ(stage<&in_a_wait>(), 0);
    CHECK(traced("q..p..T."));
}

// Whoever holds a lock inside a critical region goes on until it leaves it.
static uint32_t in_a_region(X86Context& ctx, uint32_t) {
    call(ctx, "KeEnterCriticalRegion");
    t_trace += 'c';
    cpu().yield();
    t_trace += 'C';
    call(ctx, "KeLeaveCriticalRegion");
    t_trace += 'x';
    return 0;
}
static uint32_t region(X86Context& ctx, uint32_t) {
    const uint32_t r = start<&in_a_region>().kthread;
    turn();
    CHECK_EQ(call(ctx, "KeSuspendThread", {r}), 0u);
    turn();
    turn();
    CHECK_EQ(call(ctx, "KeResumeThread", {r}), 1u);
    turn();
    return 0;
}
TEST_CASE(critical_region) {
    CHECK_EQ(stage<&region>(), 0);
    CHECK(traced("c.C..x."));
}

TEST_MAIN_BEGIN
    RUN(priorities);
    RUN(who_runs_first);
    RUN(slices_of_time);
    RUN(suspended);
    RUN(suspended_in_a_wait);
    RUN(critical_region);
TEST_MAIN_END
