// Critical sections: the counters that a title can see, and several threads at one section. "console": the numbers xbox_kernel_test_suite read on one.
#include "test_threads.hpp"

using namespace threads_test;

static uint32_t t_section, t_done;

static RtlCriticalSection& at(uint32_t section) { return *k().ptr<RtlCriticalSection>(section); }
static bool is(uint32_t section, int32_t locks, int32_t entries, uint32_t owner) {
    const RtlCriticalSection& s = at(section);
    const bool same = s.LockCount == locks && s.RecursionCount == entries && s.OwningThread == owner;
    if (!same) std::printf("  it is %d, %d, %08X\n", int(s.LockCount), int(s.RecursionCount), unsigned(s.OwningThread));
    return same;
}
static uint32_t fresh(X86Context& ctx) {
    const uint32_t s = c().memory(sizeof(RtlCriticalSection));
    std::memset(k().ptr<char>(s), 0x55, sizeof(RtlCriticalSection));                    // as in a structure that nobody cleared
    call(ctx, "RtlInitializeCriticalSection", {s});
    return s;
}

static uint32_t one_thread(X86Context& ctx, uint32_t) {
    const uint32_t s = fresh(ctx), me = self();
    CHECK(is(s, -1, 0, 0) && state(s) == 0);                // console
    call(ctx, "RtlEnterCriticalSection", {s});
    CHECK(is(s, 0, 1, me));                                 // console
    call(ctx, "RtlEnterCriticalSection", {s});
    CHECK(is(s, 1, 2, me));                                 // console
    CHECK_EQ(call(ctx, "RtlTryEnterCriticalSection", {s}) & 0xFF, 1u);
    CHECK(is(s, 2, 3, me));
    call(ctx, "RtlLeaveCriticalSection", {s});
    call(ctx, "RtlLeaveCriticalSection", {s});
    CHECK(is(s, 0, 1, me));
    call(ctx, "RtlLeaveCriticalSection", {s});
    CHECK(is(s, -1, 0, 0) && state(s) == 0);
    CHECK_EQ(call(ctx, "RtlTryEnterCriticalSection", {s}) & 0xFF, 1u);
    CHECK(is(s, 0, 1, me));
    call(ctx, "RtlLeaveCriticalSection", {s});
    CHECK(is(s, -1, 0, 0));

    // With a region around it: console: every entry counts, only the last exit does.
    CHECK_EQ(block(me).KernelApcDisable, 0);
    call(ctx, "RtlEnterCriticalSectionAndRegion", {s});
    CHECK(is(s, 0, 1, me) && block(me).KernelApcDisable == -1);
    call(ctx, "RtlEnterCriticalSectionAndRegion", {s});
    CHECK(is(s, 1, 2, me) && block(me).KernelApcDisable == -2);
    call(ctx, "RtlLeaveCriticalSectionAndRegion", {s});
    CHECK(is(s, 0, 1, me) && block(me).KernelApcDisable == -2);
    call(ctx, "RtlLeaveCriticalSectionAndRegion", {s});
    CHECK(is(s, -1, 0, 0) && block(me).KernelApcDisable == -1);
    call(ctx, "KeLeaveCriticalRegion");
    return 0;
}
TEST_CASE(counters) { CHECK_EQ(stage<&one_thread>(), 0); }

static uint32_t enters(X86Context& ctx, uint32_t letter) {
    t_trace += char(letter);
    CHECK_EQ(call(ctx, "RtlTryEnterCriticalSection", {t_section}) & 0xFF, 0u);          // it is another's
    call(ctx, "RtlEnterCriticalSection", {t_section});
    t_trace += char(letter - 32);
    CHECK(at(t_section).OwningThread == self() && at(t_section).RecursionCount == 1);
    turn();                                                                             // the others get the processor, and not the section
    CHECK(at(t_section).OwningThread == self() && at(t_section).RecursionCount == 1);
    ++t_done;
    call(ctx, "RtlLeaveCriticalSection", {t_section});
    return 0;
}
static uint32_t waits_in_a_row(X86Context& ctx, uint32_t) {
    t_section = fresh(ctx);
    t_done = 0;
    call(ctx, "RtlEnterCriticalSection", {t_section});
    call(ctx, "RtlEnterCriticalSection", {t_section});
    for (const uint32_t letter : {'a', 'b', 'c'}) start<&enters>(letter);
    sleep_us(ctx, 1000);
    CHECK(is(t_section, 4, 2, self()) && t_done == 0);      // two entries and three who wait
    call(ctx, "RtlLeaveCriticalSection", {t_section});
    sleep_us(ctx, 1000);
    CHECK(is(t_section, 3, 1, self()) && t_done == 0);      // once is not enough
    call(ctx, "RtlLeaveCriticalSection", {t_section});
    sleep_us(ctx, 1000);
    CHECK(is(t_section, -1, 0, 0) && t_done == 3 && state(t_section) == 0);
    std::erase(t_trace, '.');
    return 0;
}
TEST_CASE(who_waits_longest_is_next) {
    CHECK_EQ(stage<&waits_in_a_row>(), 0);
    CHECK(traced("abcABC"));
}

// The section goes to the one that waits, not to the one that is quick: between the two it belongs to nobody and is not free.
static uint32_t handed_over(X86Context& ctx, uint32_t) {
    t_section = fresh(ctx);
    t_done = 0;
    call(ctx, "RtlEnterCriticalSection", {t_section});
    start<&enters>('a', 2);
    sleep_us(ctx, 1000);
    CHECK(is(t_section, 1, 1, self()));
    call(ctx, "RtlLeaveCriticalSection", {t_section});      // the waiter's priority is low: it has not run yet
    CHECK(is(t_section, 0, 0, 0) && t_done == 0);
    CHECK_EQ(call(ctx, "RtlTryEnterCriticalSection", {t_section}) & 0xFF, 0u);
    t_trace += '(';
    call(ctx, "RtlEnterCriticalSection", {t_section});
    t_trace += ')';
    CHECK(is(t_section, 0, 1, self()) && t_done == 1);
    call(ctx, "RtlLeaveCriticalSection", {t_section});
    CHECK(is(t_section, -1, 0, 0));
    return 0;
}
TEST_CASE(to_the_waiter) {
    CHECK_EQ(stage<&handed_over>(), 0);
    CHECK(traced("a(A.)"));
}

// A section in the title's data that nothing but its "free" was written into.
static uint32_t never_initialized(X86Context& ctx, uint32_t) {
    t_section = c().memory(sizeof(RtlCriticalSection));
    t_done = 0;
    at(t_section).LockCount = -1;
    call(ctx, "RtlEnterCriticalSection", {t_section});
    CHECK(is(t_section, 0, 1, self()));
    start<&enters>('a');
    start<&enters>('b');
    sleep_us(ctx, 1000);
    CHECK(is(t_section, 2, 1, self()) && t_done == 0);
    call(ctx, "RtlLeaveCriticalSection", {t_section});
    sleep_us(ctx, 1000);
    CHECK(is(t_section, -1, 0, 0) && t_done == 2);
    std::erase(t_trace, '.');
    return 0;
}
TEST_CASE(from_zeros) {
    CHECK_EQ(stage<&never_initialized>(), 0);
    CHECK(traced("abAB"));
}

TEST_MAIN_BEGIN
    RUN(counters);
    RUN(who_waits_longest_is_next);
    RUN(to_the_waiter);
    RUN(from_zeros);
TEST_MAIN_END
