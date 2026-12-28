// Waits for several objects at a time, mutants whose owner ended, and time limits.
#include "test_threads.hpp"

using namespace threads_test;

static uint32_t t_event, t_mutant, t_semaphore, t_result, t_when;
static uint32_t list(std::initializer_list<uint32_t> objects) {
    const uint32_t at = c().memory(uint32_t(objects.size()) * 4);
    uint32_t n = 0;
    for (const uint32_t o : objects) c().word(at + 4 * n++) = o;
    return at;
}
enum : uint32_t { kAll = 0, kAny = 1 };
static uint32_t wait_many(X86Context& ctx, std::initializer_list<uint32_t> objects, uint32_t type, uint32_t limit = 0) {
    return call(ctx, "KeWaitForMultipleObjects", {uint32_t(objects.size()), list(objects), type, 0, 0, 0, limit, 0});
}

static uint32_t wants_all(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_many(ctx, {t_event, t_mutant, t_semaphore}, kAll), 0u);
    CHECK_EQ(k().ptr<KMutant>(t_mutant)->OwnerThread, cpu().current().kthread);
    t_trace += 'A';
    CHECK_EQ(call(ctx, "KeReleaseMutant", {t_mutant, 0, 0, 0}), 0u);
    return 0;
}
static uint32_t wants_event(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_for(ctx, t_event), 0u);
    t_trace += 'e';
    return 0;
}
static uint32_t all_or_none(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    t_mutant = mutant(ctx, true);
    t_semaphore = semaphore(ctx, 0, 5);
    start<&wants_all>();
    cpu().yield();
    call(ctx, "KeReleaseSemaphore", {t_semaphore, 0, 1, 0});
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    cpu().yield();
    CHECK(state(t_event) == 1 && state(t_semaphore) == 1);  // two of three: nothing is touched
    start<&wants_event>();                                  // and somebody else may have it
    cpu().yield();
    CHECK_EQ(state(t_event), 0);
    call(ctx, "KeReleaseMutant", {t_mutant, 0, 0, 0});
    cpu().yield();
    CHECK(state(t_mutant) == 1 && state(t_semaphore) == 1);
    t_trace += '.';
    call(ctx, "KeSetEvent", {t_event, 0, 0});               // the third one
    CHECK(state(t_event) == 0 && state(t_semaphore) == 0 && state(t_mutant) == 0);
    cpu().yield();
    CHECK_EQ(state(t_mutant), 1);
    // The same object twice is one object.
    call(ctx, "KeReleaseSemaphore", {t_semaphore, 0, 1, 0});
    CHECK_EQ(wait_many(ctx, {t_semaphore, t_semaphore}, kAll), 0u);
    CHECK_EQ(state(t_semaphore), 0);
    return 0;
}
TEST_CASE(wait_all) {
    CHECK_EQ(stage<&all_or_none>(), 0);
    CHECK(traced("e.A"));
}

static uint32_t wants_any(X86Context& ctx, uint32_t) {
    for (int n = 0; n < 3; ++n) t_trace += char('0' + wait_many(ctx, {t_event, t_mutant, t_semaphore}, kAny));
    return 0;
}
static uint32_t any(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    t_mutant = mutant(ctx, true);
    t_semaphore = semaphore(ctx, 0, 5);
    Thread& t = start<&wants_any>();
    cpu().yield();
    call(ctx, "KeReleaseSemaphore", {t_semaphore, 0, 1, 0});
    cpu().yield();
    call(ctx, "KeReleaseMutant", {t_mutant, 0, 0, 0});
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    CHECK_EQ(state(t_event), 1);                            // its wait was over with the mutant
    CHECK_EQ(k().ptr<KMutant>(t_mutant)->OwnerThread, t.kthread);
    cpu().yield();                                          // the first of those that are there, and the event is before the mutant it owns
    CHECK_EQ(state(t_event), 0);
    CHECK_EQ(call(ctx, "KeWaitForMultipleObjects", {0, 0, kAny, 0, 0, 0, 0, 0}), uint32_t(kStatusInvalidParameter));
    CHECK_EQ(call(ctx, "KeWaitForMultipleObjects", {65, 0, kAny, 0, 0, 0, 0, 0}), uint32_t(kStatusInvalidParameter));
    return 0;
}
TEST_CASE(wait_any) {
    CHECK_EQ(stage<&any>(), 0);
    CHECK(traced("210"));
}

// ---------------------------------------------------------------------------------------------------- the owner ends
static uint32_t takes_and_ends(X86Context& ctx, uint32_t) {
    CHECK_EQ(wait_for(ctx, t_mutant), 0u);
    CHECK_EQ(wait_for(ctx, t_mutant), 0u);
    sleep_us(ctx, 1000);
    t_trace += '!';
    return call(ctx, "PsTerminateSystemThread", {5});
}
static uint32_t inherits(X86Context& ctx, uint32_t name) {
    const uint32_t s = name == 'm' ? wait_many(ctx, {t_event, t_mutant}, kAny) : wait_for(ctx, t_mutant);
    t_trace += char(name);
    t_trace += s == 0x80 ? '8' : s == 0x81 ? '9' : s == 0 ? '0' : '?';
    CHECK_EQ(k().ptr<KMutant>(t_mutant)->Abandoned, 0);
    call(ctx, "KeReleaseMutant", {t_mutant, 0, 0, 0});
    return 0;
}
static uint32_t abandoned(X86Context& ctx, uint32_t first) {
    t_event = event(ctx, 1);
    t_mutant = mutant(ctx, false);
    start<&takes_and_ends>();
    cpu().yield();
    start<&inherits>(first);
    start<&inherits>('b');
    sleep_us(ctx, 2000);
    CHECK_EQ(state(t_mutant), 1);
    // Nobody waits when it is given up: the next one learns of it.
    start<&takes_and_ends>();
    sleep_us(ctx, 2000);
    CHECK(state(t_mutant) == 1 && k().ptr<KMutant>(t_mutant)->Abandoned == 1);
    CHECK_EQ(wait_for(ctx, t_mutant), 0x80u);
    CHECK_EQ(call(ctx, "KeReleaseMutant", {t_mutant, 0, 0, 0}), 0u);
    // Given up on purpose.
    CHECK_EQ(wait_for(ctx, t_mutant), 0u);
    call(ctx, "KeReleaseMutant", {t_mutant, 0, 1, 0});
    CHECK_EQ(wait_for(ctx, t_mutant), 0x80u);
    call(ctx, "KeReleaseMutant", {t_mutant, 0, 0, 0});
    return 0;
}
static uint32_t abandoned_to_one(X86Context& ctx, uint32_t) { return abandoned(ctx, 'a'); }
static uint32_t abandoned_to_many(X86Context& ctx, uint32_t) { return abandoned(ctx, 'm'); }
TEST_CASE(abandoned_mutants) {
    CHECK_EQ(stage<&abandoned_to_one>(), 0);
    CHECK(traced("!a8b0!"));
    CHECK_EQ(stage<&abandoned_to_many>(), 0);
    CHECK(traced("!m9b0!"));
}

// ---------------------------------------------------------------------------------------------------- time limits
static uint32_t setter(X86Context& ctx, uint32_t microseconds) {
    sleep_us(ctx, microseconds);
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    return 0;
}
static uint32_t limits(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    uint64_t begin = now();
    CHECK_EQ(wait_for(ctx, t_event, in_us(3300)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), begin + 3'300'000);                     // to the nanosecond
    // A date
    begin = now();
    CHECK_EQ(wait_for(ctx, t_event, date(k().system_time() + 25'000)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), begin + 2'500'000);
    CHECK_EQ(wait_for(ctx, t_event, date(k().system_time() - 1)), uint32_t(kStatusTimeout));       // that is over
    CHECK_EQ(wait_for(ctx, t_event, date(1)), uint32_t(kStatusTimeout));
    CHECK_EQ(wait_for(ctx, t_event, in_us(0)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), begin + 2'500'000);
    // It comes in time
    start<&setter>(700);
    CHECK_EQ(wait_for(ctx, t_event, in_us(1000)), 0u);
    CHECK_EQ(now(), begin + 3'200'000);
    CHECK_EQ(state(t_event), 0);
    // and the old limit is forgotten: it does not end the next wait.
    begin = now();
    CHECK_EQ(wait_for(ctx, t_event, in_us(5000)), uint32_t(kStatusTimeout));
    CHECK_EQ(now(), begin + 5'000'000);
    // At the same moment, what was asked for first happens first: the limit, and the event stays for the next one.
    start<&setter>(1000);
    CHECK_EQ(wait_for(ctx, t_event, in_us(1000)), uint32_t(kStatusTimeout));
    sleep_us(ctx, 10);
    CHECK_EQ(state(t_event), 1);
    // As long as there is: a wait that another one ends.
    call(ctx, "KeResetEvent", {t_event});
    start<&setter>(100);
    const uint32_t longest = date(uint64_t(1) << 63);
    CHECK_EQ(wait_for(ctx, t_event, longest), 0u);
    start<&setter>(100);
    CHECK_EQ(wait_for(ctx, t_event, date(0x7FFFFFFFFFFFFFFF)), 0u);
    // All of several with a limit
    CHECK_EQ(wait_many(ctx, {t_event, event(ctx, 0, true)}, kAll, in_us(100)), uint32_t(kStatusTimeout));
    CHECK_EQ(call(ctx, "KeDelayExecutionThread", {0, 0, in_us(0)}), 0u);
    return 0;
}
TEST_CASE(time_limits) { CHECK_EQ(stage<&limits>(), 0); }

// A sleep of no time lets the others of the same priority run.
static uint32_t letter(X86Context&, uint32_t name) { t_trace += char(name); return 0; }
static uint32_t no_time(X86Context& ctx, uint32_t) {
    start<&letter>('a');
    sleep_us(ctx, 0);
    t_trace += '.';
    start<&letter>('b');
    CHECK_EQ(call(ctx, "NtYieldExecution"), 0u);
    t_trace += '.';
    CHECK_EQ(call(ctx, "NtYieldExecution"), 0x40000024u);   // nobody else was there
    start<&letter>('c', 7);
    CHECK_EQ(call(ctx, "NtYieldExecution"), 0x40000024u);
    t_trace += '.';
    return 0;
}
TEST_CASE(giving_way) {
    CHECK_EQ(stage<&no_time>(), 0);
    CHECK(traced("a.b..c"));
}

// What a wait leaves in the thread's block, which a title or its debugger may look at.
static uint32_t t_watched;
static uint32_t watched(X86Context& ctx, uint32_t) { return call(ctx, "KeWaitForSingleObject", {t_event, 6, 1, 1, 0}); }
static uint32_t looks(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    t_watched = start<&watched>().kthread;
    const KThread& b = *k().ptr<KThread>(t_watched);
    CHECK_EQ(b.State, 1);
    cpu().yield();
    CHECK(b.State == 5 && b.Alertable == 1 && b.WaitMode == 1 && b.WaitReason == 6 && b.ContextSwitches == 1);
    CHECK_EQ(k().ptr<KThread>(cpu().current().kthread)->State, 2);
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    CHECK_EQ(b.State, 1);
    return 0;
}
TEST_CASE(thread_block) { CHECK_EQ(stage<&looks>(), 0); }

TEST_MAIN_BEGIN
    RUN(wait_all);
    RUN(wait_any);
    RUN(abandoned_mutants);
    RUN(time_limits);
    RUN(giving_way);
    RUN(thread_block);
TEST_MAIN_END
