// The three lines: levels and their mask, level 7, what waits, `stop`, one inside another, and when the processor looks.
#include "m68k_support.hpp"

using namespace m68k_test;

namespace {

TEST_CASE(levels_and_the_mask) {
    for (unsigned mask = 0; mask < 8; ++mask) {
        for (unsigned level = 1; level < 7; ++level) {
            Machine m;
            m.r.sr = uint16_t(0x2000 | mask << 8 | X | Z);
            m.memory.words(kCode, {0x4E71, 0x4E71});
            m.cpu.set_registers(m.r);
            m.cpu.set_interrupt(level);
            const int clocks = m.cpu.run(1);
            const Registers r = m.cpu.registers();
            if (level > mask) {
                CHECK_EQ(clocks, 44);
                CHECK_EQ(r.pc, handler(24 + level));
                CHECK_EQ(r.sr, int(0x2000 | level << 8 | X | Z));   // its own level is masked now
                CHECK_EQ(r.a[7], kStack - 6);
                CHECK_EQ(m.memory.get(kStack - 6, 2), uint32_t(m.r.sr));
                CHECK_EQ(m.memory.get(kStack - 4, 4), kCode);
                CHECK_EQ(m.cpu.run(1), 10);                         // the line is still up: not again
                CHECK_EQ(m.cpu.registers().a[7], kStack - 6);
            } else {
                CHECK_EQ(clocks, 4);
                CHECK_EQ(r.pc, kCode + 2);
                CHECK_EQ(r.sr, m.r.sr);
            }
        }
    }
}

// The mask opens: what waited comes before the next instruction. rte closes the circle.
TEST_CASE(what_waits) {
    Machine m;
    m.cpu.set_interrupt(3);
    m.memory.words(handler(27), {0x5240, 0x4E73});                  // addq.w #1,d0; rte
    CHECK_EQ(m.run({0x4E71, 0x46FC, 0x2300, 0x46FC, 0x2200, 0x4E71}, 3), 4 + 16 + 16);
    CHECK_EQ(m.r.pc, kCode + 10);
    CHECK_EQ(m.r.sr, 0x2200);
    m.cpu.set_registers(m.r);
    CHECK_EQ(m.cpu.run(1), 44);
    CHECK_EQ(m.cpu.run(4 + 20), 24);
    CHECK_EQ(m.cpu.registers().pc, kCode + 10);
    CHECK_EQ(m.cpu.registers().sr, 0x2200);
    CHECK_EQ(m.cpu.run(1), 44);                                     // nobody has taken the line down
    m.cpu.set_interrupt(0);
    m.cpu.run(24);
    CHECK_EQ(m.cpu.run(1), 4);
    CHECK_EQ(m.cpu.registers().pc, kCode + 12);
    CHECK_EQ(m.cpu.registers().d[0], 2u);
    CHECK_EQ(m.cpu.registers().a[7], kStack);
}

// Level 7 cannot be masked. It is answered when it comes, once, and again when it goes and comes, or when the mask is taken below 7 under it.
TEST_CASE(level_seven) {
    Machine m;
    m.memory.words(kCode, {0x4E71, 0x4E71, 0x4E71, 0x46FC, 0x2600, 0x4E71});
    m.memory.words(handler(31), {0x4E73});
    m.cpu.set_registers(m.r);
    m.cpu.set_interrupt(7);
    CHECK_EQ(m.cpu.run(1), 44);
    CHECK_EQ(m.cpu.registers().pc, handler(31));
    CHECK_EQ(m.cpu.run(1), 20);
    CHECK_EQ(m.cpu.run(1), 4);                                      // the program goes on although the line is up
    m.cpu.set_interrupt(7);                                         // no change
    CHECK_EQ(m.cpu.run(1), 4);
    m.cpu.set_interrupt(0);
    m.cpu.set_interrupt(7);
    CHECK_EQ(m.cpu.run(1), 44);
    m.cpu.run(1);
    CHECK_EQ(m.cpu.run(1), 4);
    CHECK_EQ(m.cpu.run(1), 16);                                     // the mask goes to 6
    CHECK_EQ(m.cpu.run(1), 44);
    // Come and gone before the processor looked: it was seen.
    Machine q;
    q.memory.words(kCode, {0x4E71});
    q.cpu.set_registers(q.r);
    q.cpu.set_interrupt(7);
    q.cpu.set_interrupt(0);
    CHECK_EQ(q.cpu.run(1), 44);
    CHECK_EQ(q.cpu.registers().pc, handler(31));
}

TEST_CASE(stopped) {
    Machine m;
    m.memory.words(handler(25 + 3), {0x5240, 0x4E73});
    CHECK_EQ(m.run({0x4E72, 0x2300, 0x5241}), 4);                   // stop #$2300; addq.w #1,d1
    CHECK(m.cpu.state() == State::stopped);
    CHECK_EQ(m.r.sr, 0x2300);
    CHECK_EQ(m.r.pc, kCode + 4);
    CHECK_EQ(m.cpu.run(1000), 1000);                                // time passes
    m.cpu.set_interrupt(3);                                         // below the mask
    CHECK_EQ(m.cpu.run(77), 77);
    CHECK(m.cpu.state() == State::stopped);
    m.cpu.set_interrupt(4);
    CHECK_EQ(m.cpu.run(1), 44);
    CHECK(m.cpu.state() == State::running);
    CHECK_EQ(m.memory.get(kStack - 4, 4), kCode + 4);
    m.cpu.set_interrupt(0);
    CHECK_EQ(m.cpu.run(24 + 4), 24 + 4);                            // the handler, and what is behind the stop
    CHECK_EQ(m.cpu.registers().d[0], 1u);
    CHECK_EQ(m.cpu.registers().d[1], 1u);
    CHECK_EQ(m.cpu.registers().sr, 0x2300);

    Machine q;                                                      // it waits already: stop takes no time
    q.cpu.set_interrupt(5);
    CHECK_EQ(q.run({0x4E72, 0x2000}, 2), 4 + 44);
    CHECK_EQ(q.r.pc, handler(29));
}

// A higher level inside a handler, a lower one behind it.
TEST_CASE(one_inside_another) {
    Machine m;
    m.r.sr = 0x2000;
    m.memory.words(kCode, {0x60FE});
    m.memory.words(handler(26), {0x5240, 0x5240, 0x4E73});          // level 2
    m.memory.words(handler(29), {0x5241, 0x4E73});                  // level 5
    m.cpu.set_registers(m.r);
    m.cpu.set_interrupt(2);
    CHECK_EQ(m.cpu.run(44 + 4), 48);
    m.cpu.set_interrupt(5);
    CHECK_EQ(m.cpu.run(1), 44);
    CHECK_EQ(m.cpu.registers().sr, 0x2500);
    CHECK_EQ(m.memory.get(kStack - 12, 2), 0x2200u);
    CHECK_EQ(m.memory.get(kStack - 10, 4), handler(26) + 2);
    m.cpu.set_interrupt(1);                                         // must wait for both
    CHECK_EQ(m.cpu.run(4 + 20 + 4 + 20), 48);
    CHECK_EQ(m.cpu.registers().pc, kCode);
    CHECK_EQ(m.cpu.registers().d[0], 2u);
    CHECK_EQ(m.cpu.registers().d[1], 1u);
    CHECK_EQ(m.cpu.run(1), 44);
    CHECK_EQ(m.cpu.registers().pc, handler(25));
}

// For the user, on the supervisor's stack; and with tracing, which comes first.
TEST_CASE(from_the_user_and_while_tracing) {
    Machine m;
    m.user();
    m.r.sr = 0x0000;
    m.memory.words(kCode, {0x4E71});
    m.cpu.set_registers(m.r);
    m.cpu.set_interrupt(1);
    CHECK_EQ(m.cpu.run(1), 44);
    const Registers r = m.cpu.registers();
    CHECK_EQ(r.sr, 0x2100);
    CHECK_EQ(r.a[7], kStack - 6);
    CHECK_EQ(r.usp, kUserStack);

    Machine t;
    t.r.sr = 0xA000;
    t.memory.words(kCode, {0x4E71, 0x4E71});
    t.cpu.set_registers(t.r);
    CHECK_EQ(t.cpu.run(1), 4);
    t.cpu.set_interrupt(6);
    CHECK_EQ(t.cpu.run(1), 34);
    CHECK_EQ(t.cpu.registers().pc, handler(9));
    CHECK_EQ(t.cpu.run(1), 44);
    CHECK_EQ(t.cpu.registers().pc, handler(30));
    CHECK_EQ(t.memory.get(kStack - 10, 4), handler(9));
}

// A device raises its line while an instruction runs: it finishes first, and a long one is not cut. The handler takes the line down.
struct Device : Memory {
    M68000* cpu = nullptr;
    uint16_t read16(uint32_t address) override {
        if (address == 0x2000) cpu->set_interrupt(4);
        if (address == 0x2002) cpu->set_interrupt(0);
        return Memory::read16(address);
    }
};
TEST_CASE(raised_by_an_instruction) {
    Device board;
    M68000 cpu(board);
    board.cpu = &cpu;
    board.vector(28, 0x500);
    board.words(0x400, {0x4CB8, 0x00FF, 0x2000, 0x4E71});           // movem.w $2000.w,d0-d7: 48 clocks. Its second word takes the line down again
    board.words(0x500, {0x4A78, 0x2002, 0x4E73});                   // tst.w $2002.w; rte
    Registers r;
    r.sr = 0x2000;
    r.pc = 0x400;
    r.a[7] = r.ssp = 0x6000;
    cpu.set_registers(r);
    CHECK_EQ(cpu.run(1), 16 + 4 * 8);
    CHECK_EQ(cpu.run(1), 4);                                        // gone before anybody looked
    board.words(0x400, {0x4A78, 0x2000, 0x4E71});                   // tst.w $2000.w
    cpu.set_registers(r);
    CHECK_EQ(cpu.run(1), 12);
    CHECK_EQ(cpu.run(1), 44);
    CHECK_EQ(board.get(0x6000 - 4, 4), 0x404u);
    CHECK_EQ(cpu.run(12 + 20), 32);
    CHECK_EQ(cpu.run(1), 4);
    CHECK_EQ(cpu.registers().pc, 0x406u);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(levels_and_the_mask);
    RUN(what_waits);
    RUN(level_seven);
    RUN(stopped);
    RUN(one_inside_another);
    RUN(from_the_user_and_while_tracing);
    RUN(raised_by_an_instruction);
TEST_MAIN_END
