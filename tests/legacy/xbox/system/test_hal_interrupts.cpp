// Vectors, lines that a title masks, and the kernel's own interrupt for DPCs.
#include "test_core.hpp"
#include "hal/interrupts.hpp"

using namespace core_test;

TEST_CASE(vectors) {
    Console c;
    const uint32_t level = c.memory(4);
    for (const uint32_t line : {uint32_t(kIrqUsb0), uint32_t(kIrqGfx), uint32_t(kIrqNet), uint32_t(kIrqApu), uint32_t(kIrqAc97), uint32_t(kIrqUsb1), uint32_t(kIrqIde), 26u}) {
        c.word(level) = 0xCCCCCCCC;
        CHECK_EQ(c.call("HalGetInterruptVector", {line, level}), 0x30 + line);
        CHECK_EQ(c.word(level), 0xCCCCCC00 | (26 - line));  // one byte
    }
    c.word(level) = 0xCCCCCCCC;
    CHECK(c.call("HalGetInterruptVector", {27, level}) == 0 && c.call("HalGetInterruptVector", {0xFFFFFFFF, level}) == 0 && c.word(level) == 0xCCCCCCCC);
}

static std::string t_trace;
static uint32_t t_interrupt, t_other;
static uint32_t service(X86Context&, uint32_t object, uint32_t context) {
    Processor& cpu = t_console->bridge.processor();
    CHECK(object == t_interrupt && context == 5 && cpu.irql() == 26 - kIrqGfx);
    cpu.set_line(kIrqGfx, false);
    t_trace += 'i';
    return 1;
}
static uint32_t masks(X86Context& ctx, uint32_t) {
    Running& c = static_cast<Running&>(*t_console);
    Processor& cpu = c.bridge.processor();
    hal::InterruptLines& lines = c.k.state<hal::InterruptLines>();
    t_interrupt = c.memory(sizeof(KInterrupt));
    t_other = c.memory(sizeof(KInterrupt));
    c.k.ptr<KInterrupt>(t_interrupt)->ServiceRoutine = c.routine<&service>("service");
    c.k.ptr<KInterrupt>(t_interrupt)->ServiceContext = 5;
    const auto ring = [&] { cpu.set_line(kIrqGfx, true); cpu.safe_point(ctx); t_trace += '.'; };

    CHECK(lines.connect(cpu, kIrqGfx, t_interrupt) && !lines.connect(cpu, kIrqGfx, t_other) && !lines.connect(cpu, 26, t_other));
    CHECK(lines.enabled(kIrqGfx) && lines.routine(kIrqGfx) == t_interrupt);
    ring();
    c.call(ctx, "HalDisableSystemInterrupt", {kIrqGfx});
    CHECK(!lines.enabled(kIrqGfx) && lines.routine(kIrqGfx) == t_interrupt);
    ring();                                                 // held back, not lost: the chip still asserts its line
    ring();
    c.call(ctx, "HalEnableSystemInterrupt", {kIrqGfx, 0});
    cpu.safe_point(ctx);
    t_trace += '.';
    ring();
    // Others are not touched.
    c.call(ctx, "HalDisableSystemInterrupt", {kIrqApu});
    c.call(ctx, "HalEnableSystemInterrupt", {200, 0});
    ring();
    lines.disconnect(cpu, kIrqGfx);
    CHECK(!lines.enabled(kIrqGfx) && lines.routine(kIrqGfx) == 0);
    ring();
    CHECK(lines.connect(cpu, kIrqGfx, t_interrupt));        // and the one that came in between
    cpu.safe_point(ctx);
    return 0;
}
TEST_CASE(masked) {
    t_trace.clear();
    Running c;
    CHECK_EQ(c.run<&masks>(), 0);
    CHECK_STR(t_trace.c_str(), "i...i.i.i..i");
}

static void deferred(X86Context&, uint32_t, uint32_t context, uint32_t, uint32_t) { t_trace += char(context); }
static uint32_t requests(X86Context& ctx, uint32_t) {
    Running& c = static_cast<Running&>(*t_console);
    Processor& cpu = c.bridge.processor();
    const uint32_t dpc = c.memory(sizeof(KDpc));
    c.k.ptr<KDpc>(dpc)->DeferredRoutine = c.routine<&deferred>("deferred");
    c.k.ptr<KDpc>(dpc)->DeferredContext = 'd';
    // At level 2 a DPC waits, whether it is asked for or not, and comes when the level falls.
    cpu.raise_irql(kDispatchLevel);
    CHECK(cpu.queue_dpc(dpc, 0, 0));
    c.call(ctx, "HalRequestSoftwareInterrupt", {2});
    t_trace += '-';
    cpu.lower_irql(kPassiveLevel);
    t_trace += '.';
    c.call(ctx, "HalRequestSoftwareInterrupt", {1});        // nobody waits for one
    c.call(ctx, "HalRequestSoftwareInterrupt", {2});
    c.call(ctx, "HalClearSoftwareInterrupt", {2});
    CHECK_EQ(cpu.irql(), kPassiveLevel);
    // On the way out of the kernel's own code there is one that nobody looked at yet: a request looks.
    c.word(ctx.fs_base + 0x24) = kDispatchLevel;
    CHECK(cpu.queue_dpc(dpc, 0, 0));
    c.word(ctx.fs_base + 0x24) = kPassiveLevel;
    t_trace += '-';
    c.call(ctx, "HalRequestSoftwareInterrupt", {2});
    t_trace += '.';
    return 0;
}
TEST_CASE(software) {
    t_trace.clear();
    Running c;
    CHECK_EQ(c.run<&requests>(), 0);
    CHECK_STR(t_trace.c_str(), "-d.-d.");
}

TEST_MAIN_BEGIN
    RUN(vectors);
    RUN(masked);
    RUN(software);
TEST_MAIN_END
