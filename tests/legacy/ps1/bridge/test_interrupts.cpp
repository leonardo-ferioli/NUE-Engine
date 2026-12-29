// Interrupts as guest code has them: a loop that waits for memory to change ends, with every register as it was; a device is commanded and answers; what holds an interrupt back and what lets it through.
#include "bridge_support.hpp"

using namespace bridge_test;

TEST_CASE(a_loop_that_waits_for_a_word) {
    Console c;
    Machine& m = c.machine;
    Context& ctx = m.context();
    m.set_irq_mask(1u << ps1::kIrqVBlank);
    mips::Event blank([&](uint64_t) { m.raise(ps1::kIrqVBlank); });
    m.clock().after(blank, 5000);
    const uint64_t due = blank.when();
    for (unsigned r = 1; r < 32; ++r) if (r != 29) mips::set32(ctx.r[r], 0x01010101u * r);
    mips::set32(ctx.hi, 0x12345678);
    mips::set32(ctx.lo, 0x9ABCDEF0);
    const uint32_t stack = mips::lo32(ctx.r[29]);
    CHECK_EQ(c.call("wait_flag", kData + 4), 1u);
    for (unsigned r = 1; r < 32; ++r) if (r != 2 && r != 4 && r != 29) CHECK_EQ(mips::lo32(ctx.r[r]), 0x01010101u * r);
    CHECK_EQ(mips::lo32(ctx.r[4]), kData + 4);
    CHECK_EQ(mips::lo32(ctx.r[29]), stack);
    CHECK(mips::lo32(ctx.hi) == 0x12345678 && mips::lo32(ctx.lo) == 0x9ABCDEF0);
    CHECK_EQ(ctx.cop0_status, kEnabled);
    CHECK_EQ(c.word(kData + 8), 1u);                                         // the handler saw the line
    CHECK_EQ(m.irq_status(), 0u);                                            // and acknowledged it
    CHECK(!m.in_exception());
    CHECK_EQ(c.kernel.taken.size(), size_t(1));
    if (c.kernel.taken.size() == 1) {
        CHECK_EQ(c.kernel.taken[0].pc, c["wait_flag"]);
        CHECK_EQ(c.kernel.taken[0].status, uint32_t(ps1::kStatusLine | 4));
        CHECK_EQ(c.kernel.taken[0].cause, 0x400u);
    }
    CHECK(m.clock().now() >= due && m.clock().now() < due + 200);            // when it was due, and not at the end of some slice
}

namespace {
// Takes a command, needs 3000 cycles for it, says so with an interrupt, and has the answer then.
struct Worker final : mips::Device {
    explicit Worker(mips::Bus& b) : bus(b) {}
    ~Worker() override { bus.clock().cancel(done); }
    mips::Bus& bus;
    uint32_t command = 0, answer = 0;
    mips::Event done{[this](uint64_t) { answer = command * 3; bus.raise(ps1::kIrqGpu); }};
    uint64_t read(uint32_t, unsigned) override { return answer; }
    void write(uint32_t, uint64_t value, unsigned) override { command = uint32_t(value); bus.clock().after(done, 3000); }
};
}  // namespace

TEST_CASE(a_device_that_is_asked_and_answers) {
    Console c;
    Worker worker(c.machine);
    c.machine.devices().add(0x1F801810, 8, worker, "test");
    for (uint32_t n = 1; n <= 20; ++n) CHECK_EQ(c.call("command_and_wait", n * 1000), n * 3000);
    CHECK_EQ(c.kernel.taken.size(), size_t(20));
    CHECK_EQ(c.machine.irq_mask(), 2u);
    CHECK_EQ(c.word(kData), 20u);
}

TEST_CASE(a_critical_section) {
    Console c;
    c.machine.set_irq_mask(1);
    mips::Event line([&](uint64_t) { c.machine.raise(0); });
    c.machine.clock().after(line, 50);
    c.call("critical");
    CHECK_EQ(c.word(kData + 16), 0u);                                        // it came, and waited
    CHECK_EQ(c.word(kData + 20), 1u);                                        // until the end of the section
    CHECK_EQ(c.kernel.syscalls.size(), size_t(2));
    if (c.kernel.syscalls.size() == 2) {
        CHECK_EQ(c.kernel.syscalls[0].pc, c["critical"] + 4);
        CHECK_EQ(c.kernel.syscalls[0].next, c["critical"] + 8);
        CHECK(c.kernel.syscalls[0].number == 1 && c.kernel.syscalls[1].number == 2);
    }
    CHECK_EQ(c.kernel.taken.size(), size_t(1));
}

// No event is due in any of these, so an interrupt that nobody drew attention to would wait far longer than the four turns of the guest's loop.
TEST_CASE(what_lets_an_interrupt_through) {
    {
        Console c;
        c.machine.raise(0);
        CHECK_EQ(c.call("with_mask", 0xFFFEu), 0u);
        CHECK_EQ(c.call("with_mask", 1u), 1u);
        c.machine.raise(0);                                                  // and one that comes when everything is open
        CHECK_EQ(c.call("with_mask", 1u), 2u);
    }
    {
        Console c;
        c.machine.set_irq_mask(1);
        c.machine.context().cop0_status = 0;
        c.machine.raise(0);
        CHECK_EQ(c.call("with_status", 0x400u), 0u);                         // the line, and interrupts off
        CHECK_EQ(c.call("with_status", 0x001u), 0u);                         // interrupts on, and the line off
        CHECK_EQ(c.call("with_status", 0x401u), 1u);
    }
    for (const bool pops : {false, true}) {                                  // whoever takes the bits down, they go down once
        Console c;
        Context& ctx = c.machine.context();
        c.kernel.pops = pops;
        c.machine.set_irq_mask(1);
        ctx.cop0_status = 0x410;
        c.machine.raise(0);
        CHECK_EQ(c.call("with_rfe"), 0u);
        CHECK_EQ(ctx.cop0_status, 0x414u);
        CHECK_EQ(c.call("with_rfe"), 1u);
        CHECK_EQ(c.kernel.returns, 2u);
    }
}

TEST_CASE(one_that_nobody_acknowledges) {
    Console c;
    c.kernel.handler = 0;
    c.machine.set_irq_mask(1);
    c.machine.raise(0);
    c.call("with_status", 0x401u);                                           // it comes again and again, as on the console, and the program still gets on
    CHECK(c.kernel.taken.size() >= 3);
    CHECK_EQ(c.machine.irq_status(), 1u);
}

TEST_CASE(waiting_in_the_host) {
    Console c;
    Machine& m = c.machine;
    Context& ctx = m.context();
    m.set_irq_mask(1);
    unsigned rang = 0;
    mips::Event bell([&](uint64_t) { ++rang; m.raise(0); });
    m.clock().after(bell, 1000000);
    const uint64_t due = bell.when();
    ctx.pc = 0x80011111;
    m.poll(ctx);                                                             // nothing yet
    CHECK(!rang && c.kernel.taken.empty());
    m.poll(ctx, true);                                                       // nothing else can run: the time goes on to the event
    CHECK(rang == 1 && c.kernel.taken.size() == 1 && m.clock().now() >= due);
    CHECK_EQ(ctx.pc, 0x80011111u);
    CHECK_EQ(c.word(kData), 1u);
    // One that can be taken already comes before the next event
    m.clock().after(bell, 1000000);
    m.raise(0);
    m.poll(ctx, true);
    CHECK(rang == 1 && c.kernel.taken.size() == 2);
    // While an exception is handled there is no other; when a kernel says that it has left it there is
    m.set_in_exception(true);
    m.raise(0);
    m.poll(ctx);
    CHECK_EQ(c.kernel.taken.size(), size_t(2));
    m.set_in_exception(false);
    CHECK(m.deliverable(ctx));
    m.poll(ctx);
    CHECK_EQ(c.kernel.taken.size(), size_t(3));
    m.clock().cancel(bell);
}

TEST_CASE(break_reaches_the_kernel) {
    Console c;
    CHECK_EQ(c.call("breaks"), 2u);
    CHECK_EQ(c.kernel.breaks.size(), size_t(1));
    if (c.kernel.breaks.size() == 1) CHECK(c.kernel.breaks[0].pc == c["breaks"] + 4 && c.kernel.breaks[0].code == 7 && c.kernel.breaks[0].next == c["breaks"] + 8);
}

TEST_MAIN_BEGIN
RUN(a_loop_that_waits_for_a_word);
RUN(a_device_that_is_asked_and_answers);
RUN(a_critical_section);
RUN(what_lets_an_interrupt_through);
RUN(one_that_nobody_acknowledges);
RUN(waiting_in_the_host);
RUN(break_reaches_the_kernel);
TEST_MAIN_END
