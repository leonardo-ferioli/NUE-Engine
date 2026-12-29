// Asynchronous procedure calls of both modes, critical regions and alerts.
#include "test_threads.hpp"

using namespace threads_test;

static uint32_t t_event;

// ---------------------------------------------------------------------------------------------------- of the user's mode, by handle
static uint64_t t_called;
static void called(X86Context&, uint32_t first, uint32_t second, uint32_t third) {
    CHECK(second == first + 1 && third == first + 2 && cpu().irql() == 0);
    t_called = now();
    t_trace += char(first);
}
static uint32_t queue_to(X86Context& ctx, uint32_t handle, uint32_t letter) { return call(ctx, "NtQueueApcThread", {handle, c().routine<&called>(), letter, letter + 1, letter + 2}); }
static uint32_t sleep_alertably(X86Context& ctx, uint64_t microseconds) { return call(ctx, "KeDelayExecutionThread", {1, 1, in_us(microseconds)}); }

static uint32_t sleeper(X86Context& ctx, uint32_t) {
    const uint64_t begin = now();
    CHECK_EQ(sleep_alertably(ctx, 10'000), uint32_t(kStatusUserApc));
    CHECK(now() == begin + 3'000'000 && t_called == now());                             // when it was queued, not at the end
    t_trace += '|';
    CHECK_EQ(call(ctx, "KeDelayExecutionThread", {1, 0, in_us(5000)}), 0u);             // not alertably: it stays in the queue
    CHECK_EQ(now(), begin + 8'000'000);
    t_trace += '|';
    CHECK_EQ(sleep_alertably(ctx, 10'000), uint32_t(kStatusUserApc));                   // at once
    CHECK_EQ(now(), begin + 8'000'000);
    CHECK_EQ(sleep_alertably(ctx, 1000), 0u);                                           // there is none any more
    CHECK_EQ(now(), begin + 9'000'000);
    return 0;
}
static uint32_t user_mode(X86Context& ctx, uint32_t) {
    const uint32_t handle = k().objects.open(start<&sleeper>().kthread);
    sleep_us(ctx, 3000);
    CHECK(queue_to(ctx, handle, 'a') == 0 && queue_to(ctx, handle, 'b') == 0);          // two, and one wait ends
    sleep_us(ctx, 1000);
    CHECK_EQ(queue_to(ctx, handle, 'c'), 0u);
    sleep_us(ctx, 10'000);
    // To itself: nothing before it waits alertably, and an object that is there comes first.
    CHECK_EQ(queue_to(ctx, 0xFFFFFFFE, 'd'), 0u);
    t_trace += '|';
    CHECK_EQ(call(ctx, "KeWaitForSingleObject", {event(ctx, 0, true), 0, 1, 1, 0}), 0u);
    t_trace += '|';
    CHECK_EQ(call(ctx, "KeWaitForSingleObject", {event(ctx, 0), 0, 1, 1, 0}), uint32_t(kStatusUserApc));
    CHECK_EQ(call(ctx, "NtQueueApcThread", {0x7770, 1, 0, 0, 0}), uint32_t(kStatusInvalidHandle));
    return 0;
}
TEST_CASE(in_a_sleep) {
    CHECK_EQ(stage<&user_mode>(), 0);
    CHECK(traced("ab||c||d"));
}

// ---------------------------------------------------------------------------------------------------- the title's own KAPC
static uint32_t kapc(X86Context& ctx, uint32_t thread, uint32_t kernel_routine, uint32_t rundown, uint32_t routine, uint32_t mode, uint32_t context) {
    const uint32_t at = c().memory(sizeof(KApc));
    call(ctx, "KeInitializeApc", {at, thread, kernel_routine, rundown, routine, mode, context});
    return at;
}
static void before_it(X86Context&, uint32_t apc, uint32_t routine, uint32_t context, uint32_t first, uint32_t second) {
    CHECK(cpu().irql() == kApcLevel && k().ptr<KApc>(apc)->Inserted == 0);
    if (c().word(routine)) {
        CHECK(c().word(context) == 'n' && c().word(first) == 1 && c().word(second) == 2);
        c().word(second) = 22;
    }
    t_trace += 's';
}
static void normal(X86Context&, uint32_t context, uint32_t first, uint32_t second) {
    CHECK(cpu().irql() == 0 && first == 1 && (second == 22 || second == 2));
    t_trace += char(context);
}
static void dropped(X86Context&, uint32_t apc) { CHECK_EQ(k().ptr<KApc>(apc)->Type, 18); t_trace += 'r'; }

static uint32_t waits(X86Context& ctx, uint32_t) {
    const uint64_t begin = now();
    CHECK_EQ(wait_for(ctx, t_event, in_us(5000)), 0u);
    CHECK_EQ(now(), begin + 2'000'000);
    t_trace += 'e';
    CHECK_EQ(wait_for(ctx, t_event, in_us(5000)), uint32_t(kStatusTimeout));            // a call in the middle does not make it longer
    CHECK_EQ(now(), begin + 7'000'000);
    t_trace += 'T';
    return 0;
}
static uint32_t kernel_mode(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    const uint32_t t = start<&waits>().kthread;
    const uint32_t full = kapc(ctx, t, c().routine<&before_it>(), 0, c().routine<&normal>(), 0, 'n'), plain_one = kapc(ctx, t, 0, 0, c().routine<&normal>(), 0, 'p');
    CHECK(k().ptr<KApc>(full)->Type == 18 && k().ptr<KApc>(full)->Thread == t && k().ptr<KApc>(full)->ApcMode == 0);
    sleep_us(ctx, 1000);
    CHECK(call(ctx, "KeInsertQueueApc", {full, 1, 2, 0}) == 1 && k().ptr<KApc>(full)->Inserted == 1);
    CHECK_EQ(call(ctx, "KeInsertQueueApc", {full, 3, 4, 0}), 0u);                       // it is there already
    CHECK_EQ(call(ctx, "KeInsertQueueApc", {plain_one, 1, 2, 0}), 1u);
    turn();                                                                             // it waits not alertably, and they run all the same
    CHECK_EQ(block(t).State, 5);
    sleep_us(ctx, 1000);
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    turn();
    sleep_us(ctx, 1000);
    CHECK_EQ(call(ctx, "KeInsertQueueApc", {full, 1, 2, 0}), 1u);
    turn();
    sleep_us(ctx, 10'000);
    return 0;
}
TEST_CASE(in_any_wait) {
    CHECK_EQ(stage<&kernel_mode>(), 0);
    CHECK(traced("snp.e.sn.T"));
}

// A thread that computes takes one at its next safe point.
static bool t_go_on;
static uint32_t computes(X86Context& ctx, uint32_t) {
    while (t_go_on) cpu().safe_point(ctx);
    return 0;
}
static void stops_it(X86Context&, uint32_t, uint32_t, uint32_t) { t_go_on = false; t_trace += 'k'; }
static uint32_t computing(X86Context& ctx, uint32_t) {
    t_go_on = true;
    const uint32_t t = start<&computes>(0, 7).kthread;
    sleep_us(ctx, 100);
    CHECK_EQ(call(ctx, "KeInsertQueueApc", {kapc(ctx, t, 0, 0, c().routine<&stops_it>(), 0, 0), 0, 0, 0}), 1u);
    CHECK(t_go_on);
    sleep_us(ctx, 100);
    CHECK(!t_go_on);
    return 0;
}
TEST_CASE(while_it_computes) {
    CHECK_EQ(stage<&computing>(), 0);
    CHECK(traced("k"));
}

static uint32_t own(X86Context& ctx, uint32_t) {
    const uint32_t n = kapc(ctx, self(), 0, 0, c().routine<&normal>(), 0, 'n'), s = kapc(ctx, self(), c().routine<&before_it>(), 0, 0, 0, 0);
    call(ctx, "KeInsertQueueApc", {n, 1, 2, 0});            // to itself: before the call returns
    t_trace += '.';
    call(ctx, "KeEnterCriticalRegion");
    call(ctx, "KeEnterCriticalRegion");
    call(ctx, "KeInsertQueueApc", {n, 1, 2, 0});
    t_trace += '.';
    call(ctx, "KeInsertQueueApc", {s, 0, 0, 0});            // without a normal routine: the region does not hold it, and it goes before the other
    t_trace += '.';
    call(ctx, "KeLeaveCriticalRegion");
    t_trace += '.';
    call(ctx, "KeLeaveCriticalRegion");
    t_trace += '.';
    CHECK_EQ(call(ctx, "KfRaiseIrql", {1}), 0u);            // the level of APCs holds both
    call(ctx, "KeInsertQueueApc", {n, 1, 2, 0});
    call(ctx, "KeInsertQueueApc", {s, 0, 0, 0});
    t_trace += '.';
    call(ctx, "KfLowerIrql", {0});
    t_trace += '.';
    return 0;
}
TEST_CASE(held_back) {
    CHECK_EQ(stage<&own>(), 0);
    CHECK(traced("n..s..n..sn."));
}

// What is still in the queue when the thread ends is given back.
static uint32_t ends(X86Context& ctx, uint32_t) { sleep_us(ctx, 100); return 0; }
static uint32_t given_back(X86Context& ctx, uint32_t) {
    const uint32_t t = start<&ends>().kthread;
    k().objects.reference(t);
    const uint32_t a = kapc(ctx, t, 0, c().routine<&dropped>(), c().routine<&normal>(), 1, 'n');
    CHECK_EQ(call(ctx, "KeInsertQueueApc", {a, 1, 2, 0}), 1u);
    sleep_us(ctx, 200);
    CHECK_EQ(k().ptr<KApc>(a)->Inserted, 0);
    CHECK_EQ(call(ctx, "KeInsertQueueApc", {a, 1, 2, 0}), 0u);                          // nobody runs it any more
    k().objects.dereference(t);
    return 0;
}
TEST_CASE(end_of_the_thread) {
    CHECK_EQ(stage<&given_back>(), 0);
    CHECK(traced("r"));
}

// ---------------------------------------------------------------------------------------------------- alerts
static uint32_t alertable(X86Context& ctx, uint32_t mode) {
    const uint32_t s = call(ctx, "KeWaitForSingleObject", {t_event, 0, mode, 1, in_us(1000)});
    t_trace += s == uint32_t(kStatusAlerted) ? 'A' : s == uint32_t(kStatusTimeout) ? 'T' : '?';
    return 0;
}
static uint32_t alerts(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    const uint32_t a = start<&alertable>(0).kthread;
    cpu().yield();
    CHECK_EQ(call(ctx, "KeAlertThread", {a, 0}), 0u);
    turn();
    const uint32_t b = start<&alertable>(0).kthread;        // a wait of the kernel's mode does not hear an alert of the user's
    cpu().yield();
    CHECK_EQ(call(ctx, "KeAlertThread", {b, 1}), 0u);
    CHECK_EQ(call(ctx, "KeAlertThread", {b, 1}), 1u);
    sleep_us(ctx, 2000);
    t_trace += '.';
    // One that nobody waits for is remembered.
    CHECK(call(ctx, "KeTestAlertThread", {0}) == 0 && call(ctx, "KeAlertThread", {self(), 0}) == 0);
    CHECK_EQ(wait_for(ctx, t_event, in_us(10)), uint32_t(kStatusTimeout));              // not by a wait that is not alertable
    CHECK(call(ctx, "KeTestAlertThread", {0}) == 1 && call(ctx, "KeTestAlertThread", {0}) == 0);
    // One that was made suspended, with an alert that its first wait finds
    Thread& s = *cpu().create({.start_routine = c().routine<&alertable>(), .start_context = 1, .suspended = true});
    CHECK_EQ(call(ctx, "KeAlertResumeThread", {s.kthread}), 1u);
    turn();
    // An APC that KeTestAlertThread saw ends the next wait of the user's mode, alertable or not.
    CHECK_EQ(queue_to(ctx, 0xFFFFFFFE, 'u'), 0u);
    CHECK_EQ(call(ctx, "KeWaitForSingleObject", {t_event, 0, 1, 0, in_us(10)}), uint32_t(kStatusTimeout));
    CHECK_EQ(call(ctx, "KeTestAlertThread", {1}), 0u);
    CHECK_EQ(call(ctx, "KeWaitForSingleObject", {t_event, 0, 1, 0, in_us(10)}), uint32_t(kStatusUserApc));
    return 0;
}
TEST_CASE(alerted) {
    CHECK_EQ(stage<&alerts>(), 0);
    CHECK(traced("A.T.A.u"));
}

// The end of an asynchronous file call, as Win32's ReadFileEx asks for it.
static void completed(X86Context&, uint32_t error, uint32_t bytes, uint32_t overlapped) { CHECK(error == 0 && bytes == 512 && c().word(overlapped + 4) == 512); t_trace += 'f'; }
static uint32_t file_call(X86Context& ctx, uint32_t) {
    const uint32_t overlapped = c().memory(20);
    *k().ptr<IoStatusBlock>(overlapped) = {kStatusSuccess, 512};
    const uint32_t dispatcher = c().bridge.exports().address(loader::ordinal_of("NtUserIoApcDispatcher"));
    CHECK_EQ(call(ctx, "NtQueueApcThread", {0xFFFFFFFE, dispatcher, c().routine<&completed>(), overlapped, 0}), 0u);
    CHECK_EQ(sleep_alertably(ctx, 10), uint32_t(kStatusUserApc));
    return 0;
}
TEST_CASE(completion_routine) {
    CHECK_EQ(stage<&file_call>(), 0);
    CHECK(traced("f"));
}

// One that failed: the routine gets Win32's error for the status, which is rtl/'s to say, and no bytes whatever the block has.
static void failed(X86Context&, uint32_t error, uint32_t bytes, uint32_t overlapped) {
    CHECK_EQ(error, 38u);                                                               // ERROR_HANDLE_EOF
    CHECK_EQ(bytes, 0u);
    CHECK_EQ(c().word(overlapped), uint32_t(kStatusEndOfFile));
    t_trace += 'e';
}
static uint32_t failing_file_call(X86Context& ctx, uint32_t) {
    const uint32_t overlapped = c().memory(20);
    *k().ptr<IoStatusBlock>(overlapped) = {kStatusEndOfFile, 77};
    const uint32_t dispatcher = c().bridge.exports().address(loader::ordinal_of("NtUserIoApcDispatcher"));
    CHECK_EQ(call(ctx, "NtQueueApcThread", {0xFFFFFFFE, dispatcher, c().routine<&failed>(), overlapped, 0}), 0u);
    CHECK_EQ(sleep_alertably(ctx, 10), uint32_t(kStatusUserApc));
    return 0;
}
TEST_CASE(completion_routine_of_a_failure) {
    CHECK_EQ(stage<&failing_file_call>(), 0);
    CHECK(traced("e"));
}

TEST_MAIN_BEGIN
    RUN(in_a_sleep);
    RUN(in_any_wait);
    RUN(while_it_computes);
    RUN(held_back);
    RUN(end_of_the_thread);
    RUN(alerted);
    RUN(completion_routine);
    RUN(completion_routine_of_a_failure);
TEST_MAIN_END
