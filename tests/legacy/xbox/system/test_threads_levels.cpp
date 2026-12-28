// The interrupt request level and what it holds back: threads, DPCs, interrupt routines. And floating point in the middle of somebody else's.
#include "test_threads.hpp"

#include <cstring>

using namespace threads_test;

static uint32_t letter(X86Context&, uint32_t name) { t_trace += char(name); return 0; }

static uint32_t levels(X86Context& ctx, uint32_t) {
    const auto level = [&] { return call(ctx, "KeGetCurrentIrql"); };
    const auto in_block = [&] { return uint32_t(*k().ptr<uint8_t>(ctx.fs_base + 0x24)); };
    CHECK(level() == 0 && call(ctx, "KeRaiseIrqlToDpcLevel") == 0 && level() == 2 && in_block() == 2);
    start<&letter>('h', 12);                                // above this one, but not above this level
    cpu().safe_point(ctx);
    t_trace += '-';
    CHECK(call(ctx, "KeRaiseIrqlToSynchLevel") == 2 && level() == 28);
    call(ctx, "KfLowerIrql", {2});
    CHECK_EQ(call(ctx, "NtYieldExecution"), 0x40000024u);
    t_trace += '-';
    call(ctx, "KfLowerIrql", {0});
    t_trace += '.';
    CHECK(call(ctx, "KfRaiseIrql", {1}) == 0 && level() == 1);
    start<&letter>('g', 12);
    cpu().reschedule();                                     // level 1 holds only APCs
    t_trace += '.';
    call(ctx, "KfRaiseIrql", {2});
    start<&letter>('f', 12);
    call(ctx, "KiUnlockDispatcherDatabase", {0});
    t_trace += '.';
    CHECK_EQ(level(), 0u);
    call(ctx, "KfRaiseIrql", {5});
    CHECK_EQ(call(ctx, "KfRaiseIrql", {3}), 5u);            // downwards: a mistake of the title that the log tells
    CHECK(c().said("raised from 5 to 3"));
    call(ctx, "KfLowerIrql", {0});
    return 0;
}
TEST_CASE(held_by_the_level) {
    CHECK_EQ(stage<&levels>(), 0);
    CHECK(traced("--h.g.f."));
}

static uint32_t dpc(X86Context& ctx, uint32_t routine, uint32_t context) {
    const uint32_t at = c().memory(sizeof(KDpc));
    call(ctx, "KeInitializeDpc", {at, routine, context});
    return at;
}
static uint32_t t_event;
static void deferred(X86Context& ctx, uint32_t object, uint32_t context, uint32_t first, uint32_t second) {
    CHECK(cpu().irql() == 2 && first == 1 && second == 2 && k().ptr<KDpc>(object)->Inserted == 0);
    CHECK(call(ctx, "KeIsExecutingDpc") != 0);
    t_trace += char(context);
    if (context == 'e') call(ctx, "KeSetEvent", {t_event, 0, 0});
}
static uint32_t waits(X86Context& ctx, uint32_t) { CHECK_EQ(wait_for(ctx, t_event), 0u); t_trace += 'w'; return 0; }
static uint32_t dpcs(X86Context& ctx, uint32_t) {
    t_event = event(ctx, 1);
    const uint32_t f = c().routine<&deferred>(), a = dpc(ctx, f, 'a'), b = dpc(ctx, f, 'b'), e = dpc(ctx, f, 'e');
    CHECK(k().ptr<KDpc>(a)->Type == 19 && k().ptr<KDpc>(a)->DeferredContext == 'a');
    CHECK_EQ(call(ctx, "KeInsertQueueDpc", {a, 1, 2}), 1u);                             // at once
    t_trace += '.';
    call(ctx, "KfRaiseIrql", {2});
    CHECK(call(ctx, "KeInsertQueueDpc", {b, 1, 2}) == 1 && call(ctx, "KeInsertQueueDpc", {a, 1, 2}) == 1 && call(ctx, "KeInsertQueueDpc", {a, 3, 4}) == 0);
    CHECK(call(ctx, "KeInsertQueueDpc", {e, 1, 2}) == 1 && call(ctx, "KeRemoveQueueDpc", {e}) == 1 && call(ctx, "KeRemoveQueueDpc", {e}) == 0);
    CHECK_EQ(call(ctx, "KeIsExecutingDpc"), 0u);
    t_trace += '-';
    call(ctx, "KfLowerIrql", {0});                          // in the order they came
    t_trace += '.';
    start<&waits>(0, 12);
    cpu().reschedule();
    call(ctx, "KeInsertQueueDpc", {e, 1, 2});               // the thread it wakes is above this one: it runs behind the DPC, before the call returns
    t_trace += '.';
    return 0;
}
TEST_CASE(deferred_calls) {
    CHECK_EQ(stage<&dpcs>(), 0);
    CHECK(traced("a.-ba.ew."));
}

static uint32_t t_interrupt;
static uint8_t service(X86Context&, uint32_t object, uint32_t context) {
    CHECK(object == t_interrupt && context == 99 && cpu().irql() == 26 - kIrqGfx);
    cpu().set_line(kIrqGfx, false);
    t_trace += 'i';
    return 1;
}
static uint8_t together(X86Context& ctx, uint32_t context) {
    CHECK(context == 77 && cpu().irql() == 26 - kIrqGfx);
    cpu().set_line(kIrqGfx, true);
    cpu().safe_point(ctx);
    t_trace += 't';
    return 5;
}
static uint32_t interrupts(X86Context& ctx, uint32_t) {
    t_interrupt = c().memory(sizeof(KInterrupt));
    const uint32_t level = c().memory(4), other = c().memory(sizeof(KInterrupt));
    const uint32_t vector = call(ctx, "HalGetInterruptVector", {kIrqGfx, level});
    const uint32_t f = c().routine<&service>();
    call(ctx, "KeInitializeInterrupt", {t_interrupt, f, 99, vector, c().word(level), 0, 1});
    call(ctx, "KeInitializeInterrupt", {other, f, 1, vector, c().word(level), 1, 0});
    const KInterrupt& i = *k().ptr<KInterrupt>(t_interrupt);
    CHECK(i.ServiceRoutine == f && i.ServiceContext == 99 && i.BusInterruptLevel == kIrqGfx && i.Irql == 26 - kIrqGfx && i.Mode == 0 && i.ShareVector == 1 && i.Connected == 0);
    CHECK(call(ctx, "KeConnectInterrupt", {t_interrupt}) == 1 && i.Connected == 1 && call(ctx, "KeConnectInterrupt", {t_interrupt}) == 0);
    CHECK_EQ(call(ctx, "KeConnectInterrupt", {other}), 0u);                             // the line has a routine
    const auto ring = [&] { cpu().set_line(kIrqGfx, true); cpu().safe_point(ctx); t_trace += '.'; };
    ring();
    CHECK_EQ(call(ctx, "KeSynchronizeExecution", {t_interrupt, c().routine<&together>(), 77}), 5u);    // the interrupt that comes in the middle waits for the end
    CHECK_EQ(cpu().irql(), 0);
    t_trace += '.';
    CHECK(call(ctx, "KeDisconnectInterrupt", {t_interrupt}) == 1 && call(ctx, "KeDisconnectInterrupt", {t_interrupt}) == 0 && i.Connected == 0);
    ring();
    CHECK_EQ(call(ctx, "KeConnectInterrupt", {t_interrupt}), 1u);
    cpu().safe_point(ctx);
    return 0;
}
TEST_CASE(interrupt_objects) {
    CHECK_EQ(stage<&interrupts>(), 0);
    CHECK(traced("i.ti..i"));
}

// ---------------------------------------------------------------------------------------------------- floating point
// A third, as the host's instruction rounds it: down it ends in a 0, to the nearest in a 1.
static uint32_t last_bit_of_a_third() {
    volatile float one = 1.0f, three = 3.0f;
    volatile float third = one / three;
    const float t = third;
    uint32_t bits;
    std::memcpy(&bits, &t, 4);
    return bits & 1;
}
constexpr uint32_t kDown = 0x3F80;                          // an MXCSR
static void rounds_down(X86Context& ctx, uint32_t, uint32_t, uint32_t, uint32_t) {
    x86::x86_ldmxcsr(ctx, kDown);
    ctx.fcw = 0x0F7F;
    ctx.xmm[3].u[0] = 5;
    CHECK_EQ(last_bit_of_a_third(), 0u);
}
static uint32_t floats(X86Context& ctx, uint32_t) {
    CHECK(last_bit_of_a_third() == 1 && ctx.fcw == 0x027F);
    ctx.xmm[3].u[0] = 9;
    call(ctx, "KeInsertQueueDpc", {dpc(ctx, c().routine<&rounds_down>(), 0), 0, 0});
    CHECK(last_bit_of_a_third() == 1 && ctx.fcw == 0x027F && ctx.mxcsr == 0x1F80 && ctx.xmm[3].u[0] == 9);

    x86::x86_ldmxcsr(ctx, kDown);
    ctx.fcw = 0x0F7F;
    ctx.fsw = 0x4100;                                       // condition codes
    ctx.ftop = 3;
    ctx.fempty = 0x07;
    const uint32_t save = c().memory(32);
    CHECK_EQ(call(ctx, "KeSaveFloatingPointState", {save}), 0u);
    CHECK(c().word(save) == 0x0F7F && c().word(save + 4) == (0x4100 | 3 << 11) && c().word(save + 28) == kDown);
    CHECK(ctx.fcw == 0x027F && ctx.fsw == 0 && ctx.ftop == 0 && ctx.fempty == 0xFF && ctx.mxcsr == 0x1F80 && last_bit_of_a_third() == 1);
    CHECK_EQ(call(ctx, "KeRestoreFloatingPointState", {save}), 0u);
    CHECK(ctx.fcw == 0x0F7F && ctx.fsw == 0x4100 && ctx.ftop == 3 && ctx.mxcsr == kDown && last_bit_of_a_third() == 0);
    x86::x86_ldmxcsr(ctx, 0x1F80);
    ctx.ftop = 0;
    return 0;
}
TEST_CASE(floating_point) { CHECK_EQ(stage<&floats>(), 0); }

TEST_MAIN_BEGIN
    RUN(held_by_the_level);
    RUN(deferred_calls);
    RUN(interrupt_objects);
    RUN(floating_point);
TEST_MAIN_END
