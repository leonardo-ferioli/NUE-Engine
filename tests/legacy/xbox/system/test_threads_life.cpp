// Threads from PsCreateSystemThreadEx to the last handle: what is in their block, who is told, how they end, and what is left of them.
#include "test_threads.hpp"
#include "ps/process.hpp"

using namespace threads_test;

static uint32_t t_out;                                      // a handle, an id
static uint32_t& out(unsigned n) { return c().word(t_out + 4 * n); }
struct How { uint32_t extension = 0, stack = 0, tls = 0, start = 0, context = 0, suspended = 0, system = 0; };
static uint32_t create(X86Context& ctx, const How& h) {
    CHECK_EQ(call(ctx, "PsCreateSystemThreadEx", {t_out, h.extension, h.stack, h.tls, t_out + 4, h.start, h.context, h.suspended, 0, h.system}), 0u);
    uint32_t kthread = 0;
    CHECK_EQ(k().objects.find(out(0), ObjectType::Thread, kthread), kStatusSuccess);
    return kthread;
}
static bool alive(uint32_t kthread) { return cpu().find(kthread) != nullptr; }

static uint32_t t_seen_tls;
static uint32_t through_the_system_routine(X86Context& ctx, uint32_t start, uint32_t context) {
    t_seen_tls = *k().ptr<uint32_t>(ctx.fs_base + 4) - block(self()).TlsData;
    CHECK(start == 0x1111 && context == 0x2222);
    t_trace += 's';
    return call(ctx, "PsTerminateSystemThread", {7});
}
static uint32_t born(X86Context& ctx, uint32_t) {
    t_out = c().memory(8);
    const uint32_t t = create(ctx, {.extension = 32, .stack = 100'000, .tls = 0x34, .start = 0x1111, .context = 0x2222, .suspended = 1, .system = c().routine<&through_the_system_routine>()});
    const uint32_t handle = out(0), id = out(1);
    const EThread& e = *k().ptr<EThread>(t);
    CHECK(handle != id && e.UniqueThread == id && e.StartAddress == 0x1111 && e.ExitStatus == kStatusPending);
    CHECK(e.Tcb.Header.Type == kThreadObject && e.Tcb.Header.SignalState == 0 && e.Tcb.SuspendCount == 1 && e.Tcb.Priority == 8 && e.Tcb.BasePriority == 8);
    CHECK(e.Tcb.StackBase - e.Tcb.StackLimit >= 100'000 && e.Tcb.TlsData != 0);
    for (uint32_t n = 0; n < 32; n += 4) CHECK_EQ(c().word(t + uint32_t(sizeof(EThread)) + n), 0u);
    const uint64_t date = uint64_t(e.CreateTime[1]) << 32 | e.CreateTime[0];
    CHECK_EQ(date, k().system_time());
    const KProcess& p = *k().ptr<KProcess>(e.Tcb.ApcState.Process);
    CHECK(e.Tcb.ApcState.Process == ps::process(k()) && block(self()).ApcState.Process == ps::process(k()) && p.BasePriority == 8 && p.ThreadQuantum == 60);
    CHECK_EQ(p.ThreadListHead.Blink, t + uint32_t(offsetof(KThread, ThreadListEntry)));

    turn();                                                 // it is suspended
    const uint32_t before = c().memory(4);
    CHECK(call(ctx, "NtResumeThread", {handle, before}) == 0 && c().word(before) == 1);
    CHECK_EQ(call(ctx, "NtWaitForSingleObject", {handle, 0, 0}), 0u);
    CHECK_EQ(t_seen_tls, 0x34u);
    // It ended. Its handle holds what is left of it.
    CHECK(alive(t) && e.ExitStatus == 7 && e.Tcb.HasTerminated == 1 && e.Tcb.Header.SignalState == 1 && e.Tcb.State == 4);
    CHECK_EQ(uint64_t(e.ExitTime[1]) << 32 | e.ExitTime[0], k().system_time());
    CHECK_EQ(call(ctx, "NtSuspendThread", {handle, 0}), uint32_t(kStatusThreadIsTerminating));
    CHECK_EQ(call(ctx, "NtQueueApcThread", {handle, 0x1111, 0, 0, 0}), uint32_t(kStatusUnsuccessful));
    uint32_t body = 0;
    CHECK_EQ(k().objects.find(id, ObjectType::Thread, body), kStatusInvalidHandle);
    CHECK(p.ThreadListHead.Blink != t + uint32_t(offsetof(KThread, ThreadListEntry)));
    CHECK_EQ(k().objects.close(handle), kStatusSuccess);
    CHECK(!alive(t));
    return 0;
}
TEST_CASE(from_begin_to_end) {
    CHECK_EQ(stage<&born>(), 0);
    CHECK(traced(".s"));
}

// Without a handle a thread goes when it ends; the short function has neither thread-local storage nor a system routine.
static uint32_t letter(X86Context&, uint32_t name) { t_trace += char(name); return 0; }
static uint32_t simple(X86Context& ctx, uint32_t) {
    t_out = c().memory(8);
    CHECK_EQ(call(ctx, "PsCreateSystemThread", {t_out, 0, c().routine<&letter>(), 'x', 0}), 0u);
    uint32_t t = 0;
    CHECK_EQ(k().objects.find(out(0), ObjectType::Thread, t), kStatusSuccess);
    CHECK(block(t).TlsData == 0);
    k().objects.close(out(0));
    CHECK(alive(t));
    turn();
    CHECK(!alive(t));
    for (int n = 0; n < 200; ++n) {                         // nothing is left behind: 200 stacks of a megabyte do not fit
        CHECK_EQ(call(ctx, "PsCreateSystemThreadEx", {t_out, 0, 1u << 20, 0, 0, c().routine<&letter>(), '-', 0, 0, 0}), 0u);
        k().objects.close(out(0));
        cpu().yield();
    }
    CHECK_EQ(t_trace.size(), size_t(202));
    // No memory for a stack: a status.
    CHECK_EQ(call(ctx, "PsCreateSystemThreadEx", {t_out, 0, 512u << 20, 0, 0, 0, 0, 0, 0, 0}), uint32_t(kStatusInsufficientResources));
    return 0;
}
TEST_CASE(without_a_handle) { CHECK_EQ(stage<&simple>(), 0); }

static uint32_t t_told;
static void told(X86Context&, uint32_t thread, uint32_t id, uint8_t is_new) {
    CHECK_EQ(k().ptr<EThread>(thread)->UniqueThread, id);
    t_told = thread;
    t_trace += is_new ? '+' : '-';
}
static uint32_t notified(X86Context& ctx, uint32_t) {
    t_out = c().memory(12);
    CHECK_EQ(call(ctx, "PsSetCreateThreadNotifyRoutine", {c().routine<&told>()}), 0u);
    out(0) = 11;
    CHECK_EQ(call(ctx, "PsQueryStatistics", {t_out}), uint32_t(kStatusInvalidParameter));
    out(0) = 12;
    CHECK(call(ctx, "PsQueryStatistics", {t_out}) == 0 && out(1) == 1);
    const uint32_t handles = out(2);
    const Thread& t = start<&letter>('x');
    CHECK_EQ(t_told, t.kthread);
    CHECK(call(ctx, "PsQueryStatistics", {t_out}) == 0 && out(1) == 2 && out(2) == handles + 1);       // its id is a handle
    turn();
    CHECK(call(ctx, "PsQueryStatistics", {t_out}) == 0 && out(1) == 1 && out(2) == handles);
    for (int n = 0; n < 7; ++n) CHECK_EQ(call(ctx, "PsSetCreateThreadNotifyRoutine", {c().routine<&told>()}), 0u);
    CHECK_EQ(call(ctx, "PsSetCreateThreadNotifyRoutine", {c().routine<&told>()}), uint32_t(kStatusInsufficientResources));
    return 0;
}
TEST_CASE(notify_routines) {
    CHECK_EQ(stage<&notified>(), 0);
    CHECK(traced("+x-.--------"));                          // and the end of this one, eight times
}

// A thread may end inside a wait's routine, with its wait, its locks and its frames: others go on.
static uint32_t t_event;
static uint32_t ends_in_an_apc(X86Context& ctx, uint32_t, uint32_t, uint32_t) { return call(ctx, "PsTerminateSystemThread", {3}); }
static uint32_t waits_alertably(X86Context& ctx, uint32_t) { return call(ctx, "KeWaitForSingleObject", {t_event, 0, 1, 1, 0}); }
static uint32_t cut_off(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    Thread& t = start<&waits_alertably>();
    k().objects.reference(t.kthread);
    cpu().yield();
    CHECK(k().dispatcher.queue_apc(t, c().routine<&ends_in_an_apc>(), 1, 2, 3));
    CHECK_EQ(wait_for(ctx, t.kthread, in_us(100)), 0u);
    CHECK_EQ(k().ptr<EThread>(t.kthread)->ExitStatus, 3);
    k().objects.dereference(t.kthread);
    call(ctx, "KeSetEvent", {t_event, 0, 0});
    CHECK_EQ(state(t_event), 1);                            // nobody takes it
    return 0;
}
TEST_CASE(end_in_a_wait) { CHECK_EQ(stage<&cut_off>(), 0); }

TEST_MAIN_BEGIN
    RUN(from_begin_to_end);
    RUN(without_a_handle);
    RUN(notify_routines);
    RUN(end_in_a_wait);
TEST_MAIN_END
