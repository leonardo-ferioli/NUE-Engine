// Several threads that wait for one object, for each type of object: who goes on, in which order, and what is left. No wait ends twice and none is forgotten.
#include "test_threads.hpp"

using namespace threads_test;

static uint32_t t_object;
static uint32_t waiter(X86Context& ctx, uint32_t name) {
    const uint32_t s = wait_for(ctx, t_object);
    t_trace += s == 0 ? char(name) : '?';
    if (k().ptr<DispatcherHeader>(t_object)->Type == kMutantObject) call(ctx, "KeReleaseMutant", {t_object, 0, 0, 0});
    return 0;
}
static void four() {
    for (const char name : {'a', 'b', 'c', 'd'}) start<&waiter>(uint32_t(name));
    cpu().yield();                                          // each of them comes to its wait
}

static uint32_t automatic(X86Context& ctx, uint32_t) {
    t_object = event(ctx, 1);
    const auto set = [&] { return call(ctx, "KeSetEvent", {t_object, 0, 0}); };
    four();
    CHECK(t_trace.empty());
    CHECK_EQ(set(), 0u);
    CHECK_EQ(state(t_object), 0);                           // it is the first one's already, though that has not run yet
    turn();
    set();
    CHECK_EQ(set(), 0u);
    turn();
    set();
    turn();
    set();                                                  // nobody is left
    CHECK_EQ(set(), 1u);
    turn();
    CHECK_EQ(state(t_object), 1);
    CHECK_EQ(call(ctx, "KeResetEvent", {t_object}), 1u);
    CHECK_EQ(call(ctx, "KeResetEvent", {t_object}), 0u);
    return 0;
}
TEST_CASE(synchronization_event) {
    CHECK_EQ(stage<&automatic>(), 0);
    CHECK(traced("a.bc.d.."));
}

// What locks hand themselves on with: who gives it away learns who has it now.
static uint32_t handed_on(X86Context& ctx, uint32_t) {
    t_object = event(ctx, 1);
    const uint32_t first = start<&waiter>('a').kthread, second = start<&waiter>('b').kthread, who = c().memory(4);
    cpu().yield();
    const auto give = [&] { call(ctx, "KeSetEventBoostPriority", {t_object, who}); return uint32_t(c().word(who)); };
    CHECK(give() == first && state(t_object) == 0);
    turn();
    CHECK(give() == second && state(t_object) == 0);
    turn();
    c().word(who) = 5;
    CHECK(give() == 5 && state(t_object) == 1);             // nobody waited: it stays set, and nobody is named
    call(ctx, "KeSetEventBoostPriority", {t_object, 0});
    CHECK_EQ(state(t_object), 1);
    return 0;
}
TEST_CASE(for_a_lock) {
    CHECK_EQ(stage<&handed_on>(), 0);
    CHECK(traced("a.b."));
}

static uint32_t manual(X86Context& ctx, uint32_t) {
    t_object = event(ctx, 0);
    four();
    CHECK_EQ(call(ctx, "KeSetEvent", {t_object, 0, 0}), 0u);
    CHECK_EQ(state(t_object), 1);                           // and stays
    turn();
    four();
    turn();
    // A pulse frees who waits, and leaves nothing for who comes later.
    call(ctx, "KeResetEvent", {t_object});
    CHECK_EQ(call(ctx, "KePulseEvent", {t_object, 0, 0}), 0u);
    four();
    turn();
    CHECK_EQ(call(ctx, "KePulseEvent", {t_object, 0, 0}), 0u);
    CHECK_EQ(state(t_object), 0);
    turn();
    return 0;
}
TEST_CASE(notification_event) {
    CHECK_EQ(stage<&manual>(), 0);
    CHECK(traced("abcd.abcd..abcd."));
}

static uint32_t counted(X86Context& ctx, uint32_t) {
    t_object = semaphore(ctx, 0, 4);
    four();
    CHECK_EQ(call(ctx, "KeReleaseSemaphore", {t_object, 0, 3, 0}), 0u);
    CHECK_EQ(state(t_object), 0);
    turn();
    CHECK_EQ(call(ctx, "KeReleaseSemaphore", {t_object, 0, 2, 0}), 0u);
    CHECK_EQ(state(t_object), 1);                           // one was for d
    turn();
    CHECK_EQ(call(ctx, "KeReleaseSemaphore", {t_object, 0, 3, 0}), 1u);
    return 0;
}
TEST_CASE(semaphores) {
    CHECK_EQ(stage<&counted>(), 0);
    CHECK(traced("abc.d."));
}
static uint32_t too_many(X86Context& ctx, uint32_t) {
    t_object = semaphore(ctx, 1, 2);
    call(ctx, "KeReleaseSemaphore", {t_object, 0, 2, 0});
    return 0;
}
TEST_CASE(over_the_limit) {                                 // an exception for who has the address, which nobody takes here
    t_trace.clear();
    Running console;
    CHECK_EQ(console.run<&too_many>(), -1);
    CHECK(console.fault.find("C0000047") != std::string::npos);
}

static uint32_t owned(X86Context& ctx, uint32_t) {
    t_object = mutant(ctx, true);
    CHECK_EQ(wait_for(ctx, t_object), 0u);                  // its owner takes it as often as it likes
    CHECK_EQ(state(t_object), -1);
    four();
    CHECK_EQ(int32_t(call(ctx, "KeReleaseMutant", {t_object, 0, 0, 0})), -1);
    turn();                                                 // still this thread's
    CHECK_EQ(int32_t(call(ctx, "KeReleaseMutant", {t_object, 0, 0, 0})), 0);
    CHECK(k().ptr<KMutant>(t_object)->OwnerThread != cpu().current().kthread && k().ptr<KMutant>(t_object)->OwnerThread != 0);
    turn();
    cpu().yield();
    cpu().yield();
    cpu().yield();
    CHECK_EQ(state(t_object), 1);
    CHECK_EQ(k().ptr<KMutant>(t_object)->OwnerThread, 0u);
    return 0;
}
TEST_CASE(mutants) {
    CHECK_EQ(stage<&owned>(), 0);
    CHECK(traced(".a.bcd"));
}
static uint32_t not_mine(X86Context& ctx, uint32_t) {
    t_object = mutant(ctx, false);
    call(ctx, "KeReleaseMutant", {t_object, 0, 0, 0});
    return 0;
}
TEST_CASE(of_another_thread) {
    t_trace.clear();
    Running console;
    CHECK_EQ(console.run<&not_mine>(), -1);
    CHECK(console.fault.find("C0000046") != std::string::npos);
}

static uint32_t of_time(X86Context& ctx, uint32_t type) {
    t_object = c().memory(sizeof(KTimer));
    call(ctx, "KeInitializeTimerEx", {t_object, type});
    four();
    const int64_t due = -10'000;                            // a millisecond
    call(ctx, "KeSetTimerEx", {t_object, uint32_t(due), uint32_t(uint64_t(due) >> 32), 1, 0});
    for (int n = 0; n < 5; ++n) { sleep_us(ctx, 1000); t_trace += '.'; }
    CHECK_EQ(call(ctx, "KeCancelTimer", {t_object}), 1u);
    return 0;
}
static uint32_t timer_for_all(X86Context& ctx, uint32_t) { return of_time(ctx, 0); }
static uint32_t timer_for_one(X86Context& ctx, uint32_t) { return of_time(ctx, 1); }
TEST_CASE(timers) {
    // The timer was set before the sleep began, so at the same moment it comes first.
    CHECK_EQ(stage<&timer_for_all>(), 0);
    CHECK(traced("abcd....."));
    CHECK_EQ(stage<&timer_for_one>(), 0);
    CHECK(traced("a.b.c.d.."));
}

static uint32_t short_life(X86Context& ctx, uint32_t) { sleep_us(ctx, 500); t_trace += '!'; return 0; }
static uint32_t until_its_end(X86Context& ctx, uint32_t) {
    t_object = start<&short_life>().kthread;
    k().objects.reference(t_object);                        // as a handle would: four of them look at it after its end
    four();
    sleep_us(ctx, 1000);
    CHECK_EQ(state(t_object), 1);
    CHECK_EQ(wait_for(ctx, t_object), 0u);
    k().objects.dereference(t_object);
    return 0;
}
TEST_CASE(threads) {
    CHECK_EQ(stage<&until_its_end>(), 0);
    CHECK(traced("!abcd"));
}

// Producers and consumers over a semaphore, twice: the same order of events every time.
static uint32_t t_items, t_made, t_used;
static uint32_t consumer(X86Context& ctx, uint32_t name) {
    for (int n = 0; n < 4; ++n) {
        CHECK_EQ(wait_for(ctx, t_items), 0u);
        ++t_used;
        t_trace += char(name);
        sleep_us(ctx, name == 'x' ? 300 : 700);
    }
    return 0;
}
static uint32_t producer(X86Context& ctx, uint32_t) {
    t_items = semaphore(ctx, 0, 100);
    t_made = t_used = 0;
    start<&consumer>('x');
    start<&consumer>('y');
    start<&consumer>('z');
    while (t_made < 12) {
        sleep_us(ctx, 400);
        const uint32_t some = t_made % 3 + 1;
        t_made += some;
        t_trace += char('0' + some);
        call(ctx, "KeReleaseSemaphore", {t_items, 0, some, 0});
        CHECK(int32_t(t_made - t_used) >= state(t_items));
    }
    return 0;
}
TEST_CASE(producer_and_consumers) {
    CHECK_EQ(stage<&producer>(), 0);
    const std::string first = t_trace;
    std::printf("  %s\n", first.c_str());
    CHECK_EQ(t_used, 12u);
    CHECK(t_made >= 12);
    CHECK_EQ(stage<&producer>(), 0);
    CHECK(first == t_trace);
}

// Threads that sleep and wake on the clock of the host: no exact times, but nobody sleeps too short or for ever.
static uint32_t t_done, t_awake;
static uint32_t sleeper(X86Context& ctx, uint32_t milliseconds) {
    Kernel& own = Kernel::of(ctx);
    const uint64_t begin = own.processor().now();
    const int64_t limit = -int64_t(milliseconds) * 10'000;
    CHECK_EQ(own.dispatcher.delay(false, &limit), kStatusSuccess);
    CHECK(own.processor().now() >= begin + uint64_t(milliseconds) * 1'000'000);
    ++t_awake;
    CHECK_EQ(own.dispatcher.release_semaphore(t_done, 1), kStatusSuccess);
    return 0;
}
static uint32_t real(X86Context& ctx, uint32_t) {
    Kernel& own = Kernel::of(ctx);
    t_done = own.allocate(sizeof(KSemaphore));
    fill_header(own, t_done, kSemaphoreObject, sizeof(KSemaphore), 0);
    own.ptr<KSemaphore>(t_done)->Limit = 10;
    const uint32_t f = own.bridge.exports().callback(&x86::host_function<&sleeper>, "sleeper");
    for (const uint32_t ms : {30u, 5u, 15u, 0u, 1u}) own.processor().create({.start_routine = f, .start_context = ms});
    const int64_t long_enough = -10ll * 10'000'000;
    for (int n = 0; n < 5; ++n) CHECK_EQ(own.dispatcher.wait(t_done, false, &long_enough), kStatusSuccess);
    const int64_t little = -20'000;
    CHECK_EQ(own.dispatcher.wait(t_done, false, &little), kStatusTimeout);
    return 0;
}
TEST_CASE(host_time) {
    Bridge bridge;
    System system{bridge};
    t_awake = 0;
    CHECK_EQ(bridge.run_from(bridge.exports().callback(&x86::host_function<&real>, "real")), 0);
    CHECK_EQ(t_awake, 5u);
}

TEST_MAIN_BEGIN
    RUN(synchronization_event);
    RUN(for_a_lock);
    RUN(notification_event);
    RUN(semaphores);
    RUN(over_the_limit);
    RUN(mutants);
    RUN(of_another_thread);
    RUN(timers);
    RUN(threads);
    RUN(producer_and_consumers);
    RUN(host_time);
TEST_MAIN_END
