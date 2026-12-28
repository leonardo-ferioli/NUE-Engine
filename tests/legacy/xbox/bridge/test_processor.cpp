// Threads, priorities, interrupts, DPCs and time. The guest's routines are host functions in the function table: what is tested is the processor, not the recompiler.
#include "nue_legacy/xbox/bridge/bridge.hpp"
#include "nue_test.h"

#include <thread>

using namespace nue::legacy::xbox;
using namespace nue::legacy::x86;

static std::string t_trace;
static Bridge* t_bridge;
static uint32_t t_event;                                                        // of the test: the thread that waits, by its KThread
static Processor& cpu() { return t_bridge->processor(); }

static uint32_t routine(X86Function* f, const char* name) { return t_bridge->exports().callback(f, name); }
struct Bed {
    StepClock clock;
    Bridge bridge{{.clock = &clock}};
    Bed() { t_bridge = &bridge; t_trace.clear(); }
};

static uint32_t low(uint32_t letter) { for (int n = 0; n < 3; ++n) { t_trace += char(letter); cpu().yield(); } return 0; }
static uint32_t starter(X86Context& ctx, uint32_t) {
    CHECK_EQ(x86_ram_load<uint32_t>(ctx.base, ctx.fs_base + 0x28), cpu().current().kthread);
    CHECK_EQ(x86_ram_load<uint32_t>(ctx.base, ctx.fs_base), 0xFFFFFFFFu);
    const uint32_t f = routine(&host_function<&low>, "low");
    cpu().create({.start_routine = f, .start_context = 'a'});
    cpu().create({.start_routine = f, .start_context = 'b'});
    cpu().create({.start_routine = f, .start_context = 'H', .priority = 12});
    t_trace += '.';
    cpu().reschedule();                                                         // H is above this one
    t_trace += '.';
    return 0;
}
TEST_CASE(turns) {
    Bed b;
    CHECK_EQ(b.bridge.run_from(routine(&host_function<&starter>, "starter")), 0);
    CHECK_STR(t_trace.c_str(), ".HHH.ababab");
}

static uint32_t with_tls(X86Context& ctx, uint32_t start, uint32_t context) {
    const uint32_t end = x86_ram_load<uint32_t>(ctx.base, ctx.fs_base + 4), data = t_bridge->memory().ptr<KThread>(cpu().current().kthread)->TlsData;
    CHECK_EQ(end - data, 0x34u);                                                // exactly
    CHECK_EQ(t_bridge->memory().ptr<KThread>(cpu().current().kthread)->StackBase - end, kFloatSaveArea);
    CHECK(ctx.esp.u32 < data && start == 5 && context == 6);
    cpu().exit(77);
}
static NtStatus t_ended;
TEST_CASE(thread_block) {
    Bed b;
    cpu().on_end = [](Thread& t) { t_ended = t.exit_status; cpu().release(t); };
    cpu().create({.tls_bytes = 0x34, .system_routine = routine(&host_function<&with_tls>, "with_tls"), .start_routine = 5, .start_context = 6});
    CHECK_EQ(cpu().run(), 0);
    CHECK_EQ(t_ended, 77);
}

// A device's interrupt: the routine runs at its level, queues a DPC, and the DPC wakes a thread.
static uint32_t t_interrupt, t_dpc;
static uint32_t service(X86Context& ctx, uint32_t object, uint32_t context) {
    CHECK(object == t_interrupt && context == 99 && cpu().irql() == 23 && cpu().in_interrupt());
    CHECK_EQ(x86_ram_load<uint8_t>(ctx.base, ctx.fs_base + 0x24), 23);
    t_trace += 'i';
    cpu().set_line(kIrqGfx, false);                                             // acknowledged
    CHECK(cpu().queue_dpc(t_dpc, 1, 2) && !cpu().queue_dpc(t_dpc, 3, 4));
    ctx.eax.u32 = ctx.ebx.u32 = 0xBAD;                                          // must not be seen by the interrupted thread
    return 1;
}
static void deferred(X86Context& ctx, uint32_t dpc, uint32_t context, uint32_t first, uint32_t second) {
    CHECK(dpc == t_dpc && context == 7 && first == 1 && second == 2 && cpu().irql() == kDispatchLevel);
    CHECK_EQ(x86_ram_load<uint32_t>(ctx.base, ctx.fs_base + 0x58), 1u);
    t_trace += 'd';
    cpu().wake(*cpu().find(t_event), 5);
}
static uint32_t waiter(X86Context& ctx, uint32_t) {
    t_event = cpu().current().kthread;
    ctx.ebx.u32 = 0x600D;
    cpu().at(cpu().now() + 1'000'000, [] { cpu().set_line(kIrqGfx, true); });
    CHECK_EQ(cpu().block(), 5u);
    CHECK_EQ(ctx.ebx.u32, 0x600Du);
    t_trace += 'w';
    // The same while it computes with the interrupt held back
    cpu().raise_irql(kHighLevel);
    cpu().set_line(kIrqGfx, true);
    for (int n = 0; n < 10; ++n) cpu().safe_point(ctx);
    t_trace += '-';
    t_event = 0xD0000000;
    cpu().lower_irql(kPassiveLevel);
    t_trace += '.';
    const uint64_t before = cpu().now();
    CHECK_EQ(cpu().block(before + 5'000'000), Processor::kWakeTimeout);
    CHECK(cpu().now() >= before + 5'000'000);
    cpu().end_run(3);
    return 0;
}
static void deferred_late(X86Context& ctx, uint32_t dpc, uint32_t context, uint32_t first, uint32_t second) {
    if (t_event == 0xD0000000) t_trace += 'D'; else deferred(ctx, dpc, context, first, second);
}
TEST_CASE(interrupts) {
    Bed b;
    Memory& m = b.bridge.memory();
    t_interrupt = m.allocate_system(sizeof(KInterrupt));
    m.ptr<KInterrupt>(t_interrupt)->ServiceRoutine = routine(&host_function<&service>, "service");
    m.ptr<KInterrupt>(t_interrupt)->ServiceContext = 99;
    t_dpc = m.allocate_system(sizeof(KDpc));
    m.ptr<KDpc>(t_dpc)->DeferredRoutine = routine(&host_function<&deferred_late>, "deferred");
    m.ptr<KDpc>(t_dpc)->DeferredContext = 7;
    cpu().connect(kIrqGfx, t_interrupt);
    CHECK_EQ(b.bridge.run_from(routine(&host_function<&waiter>, "waiter")), 3);
    CHECK_STR(t_trace.c_str(), "idw-iD.");
}

static uint32_t forever(X86Context& ctx, uint32_t) { for (;;) cpu().safe_point(ctx); }
static uint32_t blocked(uint32_t) { struct Tidy { ~Tidy() { t_trace += 't'; } } tidy; cpu().block(); return 0; }
TEST_CASE(stopping) {
    Bed b;
    cpu().create({.start_routine = routine(&host_function<&blocked>, "blocked")});
    cpu().create({.start_routine = routine(&host_function<&forever>, "forever")});
    std::thread outside([] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); cpu().stop(9); });
    CHECK_EQ(cpu().run(), 9);
    outside.join();
    CHECK_STR(t_trace.c_str(), "t");                                            // its frames were unwound
}

static uint32_t real(X86Context& ctx, uint32_t) {
    for (int n = 0; n < 3; ++n) cpu().at(cpu().now() + 1'000'000, [] { t_trace += 'x'; });
    const uint64_t end = cpu().now() + 200'000'000;
    while (t_trace.size() < 3 && cpu().now() < end) if (ctx.pending.load()) cpu().safe_point(ctx);       // as a loop of the guest does
    return 0;
}
TEST_CASE(host_time) {
    Bridge bridge;
    t_bridge = &bridge;
    t_trace.clear();
    CHECK_EQ(bridge.run_from(routine(&host_function<&real>, "real")), 0);
    CHECK_STR(t_trace.c_str(), "xxx");
}

// ---------------------------------------------------------------------------------------------------- suspension, giving way, calls of the kernel
static KThread& block(const Thread& t) { return *t_bridge->memory().ptr<KThread>(t.kthread); }
static uint32_t with_safe_points(X86Context& ctx, uint32_t letter) { for (int n = 0; n < 3; ++n) { t_trace += char(letter); cpu().yield(); cpu().safe_point(ctx); } return 0; }
static uint32_t stopped_and_not(X86Context&, uint32_t) {
    CHECK(!cpu().yield());                                                      // nobody else is there
    const uint32_t f = routine(&host_function<&low>, "low");
    Thread& s = *cpu().create({.start_routine = f, .start_context = 's', .suspended = true});
    CHECK(block(s).SuspendCount == 1 && block(s).State == 5 && !cpu().yield());
    CHECK_EQ(cpu().resume(s), 1u);
    CHECK(block(s).State == 1 && cpu().yield() && block(s).ContextSwitches == 1);
    CHECK(cpu().suspend(s) == 0 && cpu().suspend(s) == 1 && !cpu().yield());
    CHECK(cpu().resume(s) == 2 && !cpu().yield() && cpu().resume(s) == 1 && cpu().resume(s) == 0);
    t_trace += '.';
    while (cpu().yield()) {}
    // Inside a critical region nobody stops it; it stops at its first safe point outside.
    Thread& r = *cpu().create({.start_routine = routine(&host_function<&with_safe_points>, "with_safe_points"), .start_context = 'r'});
    block(r).KernelApcDisable = 0xFFFFFFFF;
    CHECK(cpu().suspend(r) == 0 && block(r).State == 1 && cpu().yield());
    block(r).KernelApcDisable = 0;
    CHECK(cpu().yield() && block(r).State == 5 && !cpu().yield());
    t_trace += '.';
    CHECK_EQ(cpu().resume(r), 1u);
    return 0;
}
TEST_CASE(suspension) {
    Bed b;
    std::string created;
    cpu().on_create = [&](Thread& t) { created += char('0' + block(t).State); };        // before it is ready
    CHECK_EQ(b.bridge.run_from(routine(&host_function<&stopped_and_not>, "stopped_and_not")), 0);
    CHECK_STR(t_trace.c_str(), "s.ssr.rr");
    CHECK_STR(created.c_str(), "555");
}

static uint32_t called(X86Context& ctx, uint32_t) {
    Thread& me = cpu().current();
    ctx.ebx.u32 = 0x600D;
    const auto ask = [&] { cpu().request_apc(me); cpu().safe_point(ctx); t_trace += '.'; };
    ask();
    CHECK_EQ(ctx.ebx.u32, 0x600Du);
    cpu().raise_irql(kApcLevel);
    ask();
    cpu().lower_irql(kPassiveLevel);
    t_trace += '.';
    CHECK(cpu().takes_apcs(me));
    block(me).KernelApcDisable = 0xFFFFFFFF;
    CHECK(!cpu().takes_apcs(me));
    return 0;
}
TEST_CASE(kernel_calls) {
    Bed b;
    cpu().on_apc = [](Thread& t) {
        CHECK(&t == &cpu().current() && !cpu().in_interrupt());
        cpu().interrupt_current([](X86Context& ctx) { ctx.ebx.u32 = 0xBAD; t_trace += 'k'; });
    };
    CHECK_EQ(b.bridge.run_from(routine(&host_function<&called>, "called")), 0);
    CHECK_STR(t_trace.c_str(), "k..k.");
}

static uint32_t boosted(X86Context& ctx, uint32_t) {
    Thread& me = cpu().current();
    cpu().boost(me, 2);
    CHECK_EQ(me.priority, 8);                                                   // off
    cpu().boosts = true;
    cpu().boost(me, 2);
    cpu().boost(me, 1);                                                         // not on top of it
    CHECK(me.priority == 10 && block(me).Priority == 10 && block(me).BasePriority == 8);
    cpu().create({.start_routine = routine(&host_function<&low>, "low"), .start_context = 'n', .priority = 9});
    const auto compute = [&](uint64_t ms) { for (const uint64_t end = cpu().now() + ms * 1'000'000; cpu().now() < end;) cpu().safe_point(ctx); };
    compute(19);
    CHECK_EQ(me.priority, 10);
    compute(2);
    CHECK_EQ(me.priority, 9);                                                   // a step for each slice of 20 ms, and the other one has its turn
    CHECK_STR(t_trace.c_str(), "n");
    compute(60);
    CHECK_EQ(me.priority, 8);
    cpu().boost(me, 20);
    CHECK_EQ(me.priority, 13);                                                  // never above 13
    cpu().set_priority(me, 9);
    compute(50);
    CHECK_EQ(me.priority, 9);                                                   // what the title sets stays
    block(me).DisableBoost = 1;
    cpu().boost(me, 2);
    CHECK_EQ(me.priority, 9);
    return 0;
}
TEST_CASE(boosts) {
    Bed b;
    CHECK_EQ(b.bridge.run_from(routine(&host_function<&boosted>, "boosted")), 0);
}

static uint32_t missing(X86Context& ctx, uint32_t) { return call_guest(ctx, t_bridge->exports().address(190), {}); }
TEST_CASE(faults) {
    Bed b;
    std::string what;
    try { b.bridge.run_from(routine(&host_function<&missing>, "missing")); } catch (const GuestFault& e) { what = e.what(); }
    CHECK(what.find("NtCreateFile (ordinal 190) is not implemented") != std::string::npos);
    CHECK(cpu().run() == 0);                                                    // and it can go on
}

TEST_MAIN_BEGIN
    RUN(turns);
    RUN(thread_block);
    RUN(interrupts);
    RUN(stopping);
    RUN(host_time);
    RUN(suspension);
    RUN(kernel_calls);
    RUN(boosts);
    RUN(faults);
TEST_MAIN_END
