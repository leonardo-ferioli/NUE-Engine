// What takes the processor out of its program and back: traps, refused words, the two stacks, tracing, address errors; what is on the stack then, where the handler begins and how long it took (manual, sections 6 and 8.14).
#include "m68k_support.hpp"

using namespace m68k_test;

namespace {

// The six bytes at the end of the supervisor's stack.
void check_frame(Machine& m, unsigned vector, uint32_t pc, uint16_t sr) {
    CHECK_EQ(m.r.pc, handler(vector));
    CHECK_EQ(m.r.a[7], kStack - 6);
    CHECK_EQ(m.r.ssp, kStack - 6);
    CHECK_EQ(m.memory.get(kStack - 6, 2), sr);
    CHECK_EQ(m.memory.get(kStack - 4, 4), pc);
    CHECK_EQ(m.r.sr & 0xA000, 0x2000);                              // supervisor, not traced
    CHECK_EQ(m.r.sr & 0x1F, sr & 0x1F);
}

TEST_CASE(traps) {
    for (unsigned n = 0; n < 16; ++n) {
        Machine m;
        m.r.sr = uint16_t(0x2300 | n);
        CHECK_EQ(m.run({uint16_t(0x4E40 | n)}), 34);
        check_frame(m, 32 + n, kCode + 2, uint16_t(0x2300 | n));
        CHECK_EQ(m.r.sr & 0x0700, 0x0300);                          // the mask stays
    }
    Machine m;
    CHECK_EQ(m.run({0x4E76}), 4);                                   // trapv
    CHECK_EQ(m.r.pc, kCode + 2);
    m.r.pc = kCode;
    m.r.sr |= V;
    CHECK_EQ(m.run({0x4E76}), 34);
    check_frame(m, 7, kCode + 2, 0x2702);
}

TEST_CASE(refused_words) {
    const struct { uint16_t word; unsigned vector; } list[] = {{0x4AFC, 4}, {0x4E74, 4}, {0x4848, 4}, {0x7100, 4}, {0x06C0, 4}, {0xA123, 10}, {0xF456, 11}};
    for (const auto& c : list) {
        Machine m;
        CHECK_EQ(m.run({c.word}), 34);
        check_frame(m, c.vector, kCode, 0x2700);                    // the word itself
    }
}

TEST_CASE(division_by_zero) {
    for (unsigned word : {0x82C0u, 0x83C0u}) {
        Machine m;
        m.r.d[0] = 0x12340000;
        m.r.d[1] = 0x55AA55AA;
        CHECK_EQ(m.run({uint16_t(word)}), 38);
        check_frame(m, 5, kCode + 2, 0x2700);
        CHECK_EQ(m.r.d[1], 0x55AA55AAu);
    }
    Machine m;                                                      // the operand's time comes on top: divu $9000,d1
    CHECK_EQ(m.run({0x82F9, 0x0000, 0x9000}), 38 + 12);
    check_frame(m, 5, kCode + 6, 0x2700);
}

TEST_CASE(bounds) {
    const struct { int16_t value, bound; bool trap; int clocks; } list[] = {
        {0, 0, false, 10}, {5, 5, false, 10}, {0x7FFF, 0x7FFF, false, 10}, {0, 0x7FFF, false, 10},
        {6, 5, true, 38}, {1, -1, true, 38}, {0x7FFF, -0x8000, true, 38},                                                                // above the bound: seen first
        {-1, 5, true, 40}, {-1, -1, true, 40}, {-2, 0x7FFF, true, 38}, {-0x8000, 0x7FFF, true, 38},                                     // below 0. The last two overflow in the comparison
    };
    for (const auto& c : list) {
        Machine m;
        m.r.d[0] = uint16_t(c.bound);
        m.r.d[1] = 0xABCD0000u | uint16_t(c.value);
        CHECK_EQ(m.run({0x4380}), c.clocks);                        // chk d0,d1
        const uint16_t flags = uint16_t((c.value < 0 ? N : 0) | (c.value == 0 ? Z : 0));
        if (c.trap) {
            check_frame(m, 6, kCode + 2, uint16_t(0x2700 | flags));
        } else {
            CHECK_EQ(m.r.pc, kCode + 2);
            CHECK_EQ(m.r.sr & N, 0);
        }
    }
}

TEST_CASE(the_user_and_the_supervisor) {
    Machine m;
    m.user();
    m.r.d[0] = 1;
    CHECK_EQ(m.run({0x3F00}), 8);                                   // move.w d0,-(sp): on its own stack
    CHECK_EQ(m.r.sr, 0x0700);
    CHECK_EQ(m.r.a[7], kUserStack - 2);
    CHECK_EQ(m.r.usp, kUserStack - 2);
    CHECK_EQ(m.r.ssp, kStack);
    m.r.pc = kCode;
    m.r.sr |= X | C;
    m.run({0x4E41});                                                // trap #1
    check_frame(m, 33, kCode + 2, 0x0700 | X | C);
    CHECK_EQ(m.r.usp, kUserStack - 2);
    // The handler looks at the user's stack pointer, changes it, and returns.
    m.memory.words(handler(33), {0x4E68, 0x5588, 0x4E60, 0x4E73});  // move usp,a0; subq.l #2,a0; move a0,usp; rte
    m.cpu.set_registers(m.r);
    CHECK_EQ(m.cpu.run(4 + 8 + 4 + 20), 4 + 8 + 4 + 20);
    m.r = m.cpu.registers();
    CHECK_EQ(m.r.a[0], kUserStack - 4);
    CHECK_EQ(m.r.pc, kCode + 2);
    CHECK_EQ(m.r.sr, 0x0700 | X | C);
    CHECK_EQ(m.r.a[7], kUserStack - 4);
    CHECK_EQ(m.r.ssp, kStack);

    // Words that are the supervisor's: the frame has the word itself, and nothing has happened.
    const Words list[] = {{0x46FC, 0x2700}, {0x007C, 0x0700}, {0x027C, 0x0000}, {0x0A7C, 0x2000}, {0x4E60}, {0x4E68}, {0x4E70}, {0x4E72, 0x2000}, {0x4E73}};
    for (const Words& program : list) {
        Machine u;
        u.user();
        u.r.sr = 0x0015;
        CHECK_EQ(u.run(program), 34);
        check_frame(u, 8, kCode, 0x0015);
        CHECK_EQ(u.r.a[0], 0u);
        CHECK_EQ(u.r.usp, kUserStack);
        CHECK(u.cpu.state() == State::running);
    }
    // The condition codes are anybody's, and so is reading the status register.
    Machine u;
    u.user();
    u.r.sr = 0x0004;
    CHECK_EQ(u.run({0x40C3}), 6);
    CHECK_EQ(u.r.d[3], 4u);
    u.r.pc = kCode;
    CHECK_EQ(u.run({0x44FC, 0xFFFF}), 16);                          // move #,ccr
    CHECK_EQ(u.r.sr, 0x001F);
    u.r.pc = kCode;
    CHECK_EQ(u.run({0x023C, 0xFF0A}), 20);                          // andi #,ccr
    CHECK_EQ(u.r.sr, 0x000A);
    u.r.pc = kCode;
    CHECK_EQ(u.run({0x003C, 0xFF05}), 20);                          // ori
    CHECK_EQ(u.r.sr, 0x000F);
    u.r.pc = kCode;
    CHECK_EQ(u.run({0x0A3C, 0xFF11}), 20);                          // eori
    CHECK_EQ(u.r.sr, 0x001E);
}

TEST_CASE(the_status_register) {
    Machine m;
    CHECK_EQ(m.run({0x46FC, 0xFFFF}), 16);                          // bits that do not exist stay 0
    CHECK_EQ(m.r.sr, 0xA71F);
    Machine q;
    q.run({0x46FC, 0x0300});                                        // the supervisor becomes the user, and the stack changes
    CHECK_EQ(q.r.sr, 0x0300);
    CHECK_EQ(q.r.a[7], kUserStack);
    CHECK_EQ(q.r.ssp, kStack);
    Machine o;
    CHECK_EQ(o.run({0x027C, 0xF8FF}), 20);                          // andi #,sr: opens the interrupts
    CHECK_EQ(o.r.sr, 0x2000);
    o.r.pc = kCode;
    o.run({0x007C, 0x0510});
    CHECK_EQ(o.r.sr, 0x2510);
    o.r.pc = kCode;
    o.run({0x0A7C, 0x0110});
    CHECK_EQ(o.r.sr, 0x2400);
    o.r.pc = kCode;
    o.memory.put(kStack - 6, 0xA11F, 2);                            // rtr takes the lower byte alone
    o.memory.put(kStack - 4, 0x2222, 4);
    o.r.a[7] = kStack - 6;
    CHECK_EQ(o.run({0x4E77}), 20);
    CHECK_EQ(o.r.sr, 0x241F);
    CHECK_EQ(o.r.pc, 0x2222u);
    CHECK_EQ(o.r.a[7], kStack);
}

TEST_CASE(calls) {
    Machine m;
    m.memory.words(0x1100, {0x4E56, 0xFFF8, 0x2D40, 0xFFFC, 0x4E5E, 0x4E75});                                                         // link a6,#-8; move.l d0,-4(a6); unlk a6; rts
    m.r.a[6] = 0x12345678;
    m.r.d[0] = 0xCAFEBABE;
    CHECK_EQ(m.run({0x6100, 0x00FE}), 18);                          // bsr $1100
    CHECK_EQ(m.r.pc, 0x1100u);
    CHECK_EQ(m.memory.get(kStack - 4, 4), kCode + 4);
    m.cpu.set_registers(m.r);
    CHECK_EQ(m.cpu.run(1), 16);
    CHECK_EQ(m.cpu.registers().a[6], kStack - 8);
    CHECK_EQ(m.cpu.registers().a[7], kStack - 16);
    CHECK_EQ(m.memory.get(kStack - 8, 4), 0x12345678u);
    CHECK_EQ(m.cpu.run(1), 16);
    CHECK_EQ(m.memory.get(kStack - 12, 4), 0xCAFEBABEu);
    CHECK_EQ(m.cpu.run(1), 12);
    CHECK_EQ(m.cpu.registers().a[6], 0x12345678u);
    CHECK_EQ(m.cpu.registers().a[7], kStack - 4);
    CHECK_EQ(m.cpu.run(1), 16);
    CHECK_EQ(m.cpu.registers().pc, kCode + 4);
    CHECK_EQ(m.cpu.registers().a[7], kStack);
}

// Conditions, all sixteen, with every setting of the four flags, by scc and by bcc and dbcc. The rules are the manual's formulas.
TEST_CASE(conditions) {
    Machine m;
    for (unsigned flags = 0; flags < 16; ++flags) {
        const bool c = flags & 1, v = flags & 2, z = flags & 4, n = flags & 8;
        const bool rules[16] = {true, false, !c && !z, c || z, !c, c, !z, z, !v, v, !n, n, (n && v) || (!n && !v), (n && !v) || (!n && v), (n && v && !z) || (!n && !v && !z), z || (n && !v) || (!n && v)};
        for (unsigned condition = 0; condition < 16; ++condition) {
            const bool holds = rules[condition];
            const auto run = [&](const Words& program) { m.r.pc = kCode; m.r.sr = uint16_t(0x2700 | flags); return m.run(program); };
            m.r.d[0] = 0x11111111;
            CHECK_EQ(run({uint16_t(0x50C0 | condition << 8)}), holds ? 6 : 4);
            CHECK_EQ(m.r.d[0], holds ? 0x111111FFu : 0x11111100u);
            CHECK_EQ(m.r.sr, 0x2700 | int(flags));
            if (condition != 1) {                                   // that one is bsr
                CHECK_EQ(run({uint16_t(0x6010 | condition << 8)}), holds ? 10 : 8);
                CHECK_EQ(m.r.pc, holds ? kCode + 0x12 : kCode + 2);
                CHECK_EQ(run({uint16_t(0x6000 | condition << 8), 0x8000}), holds ? 10 : 12);
                CHECK_EQ(m.r.pc, holds ? kCode + 2 - 0x8000 : kCode + 4);
            }
            m.r.d[0] = 0x22220005;
            CHECK_EQ(run({uint16_t(0x50C8 | condition << 8), 0xFFF0}), holds ? 12 : 10);
            CHECK_EQ(m.r.pc, holds ? kCode + 4 : kCode + 2 - 0x10);
            CHECK_EQ(m.r.d[0], holds ? 0x22220005u : 0x22220004u);
            m.r.d[0] = 0x22220000;                                  // the end of the count: only the lower word goes to -1
            CHECK_EQ(run({uint16_t(0x50C8 | condition << 8), 0xFFF0}), holds ? 12 : 14);
            CHECK_EQ(m.r.pc, kCode + 4);
            CHECK_EQ(m.r.d[0], holds ? 0x22220000u : 0x2222FFFFu);
        }
    }
}

TEST_CASE(tracing) {
    Machine m;
    m.r.sr = 0xA700;
    CHECK_EQ(m.run({0x5240, 0x5240}), 4);                           // addq.w #1,d0: it runs, and its trace is the next thing that happens
    CHECK_EQ(m.r.pc, kCode + 2);
    m.r.pc = kCode;
    m.r.d[0] = 0;
    CHECK_EQ(m.run({0x5240, 0x5240}, 2), 4 + 34);
    CHECK_EQ(m.r.d[0], 1u);
    check_frame(m, 9, kCode + 2, 0xA700);

    // A trap is traced when it has been entered: the handler of the trace returns to that of the trap.
    Machine t;
    t.r.sr = 0xA700;
    CHECK_EQ(t.run({0x4E40}, 2), 34 + 34);
    CHECK_EQ(t.r.pc, handler(9));
    CHECK_EQ(t.memory.get(kStack - 12, 2), 0x2700u);
    CHECK_EQ(t.memory.get(kStack - 10, 4), handler(32));
    CHECK_EQ(t.memory.get(kStack - 6, 2), 0xA700u);

    // A word that is refused did not run.
    Machine i;
    i.r.sr = 0xA700;
    CHECK_EQ(i.run({0x4AFC}, 2), 34 + 10);
    CHECK_EQ(i.r.pc, handler(4));
    CHECK_EQ(i.r.a[7], kStack - 6);

    // rte into a traced program: one instruction of it, then the trace.
    Machine r;
    r.memory.words(0x2000, {0x7205, 0x7206});
    r.memory.put(kStack - 6, 0x8000, 2);
    r.memory.put(kStack - 4, 0x2000, 4);
    r.r.a[7] = r.r.ssp = kStack - 6;
    CHECK_EQ(r.run({0x4E73}, 3), 20 + 4 + 34);
    CHECK_EQ(r.r.d[1], 5u);
    check_frame(r, 9, 0x2002, 0x8000);
}

// Sixteen bits at an odd address. Fourteen bytes on the stack: what was tried, the address, the instruction, and then as always.
TEST_CASE(address_errors) {
    const auto check = [](Machine& m, uint16_t tried, uint32_t address, uint16_t word, uint16_t sr) {
        CHECK_EQ(m.r.pc, handler(3));
        CHECK_EQ(m.r.a[7], kStack - 14);
        CHECK_EQ(m.memory.get(kStack - 14, 2) & 0x1F, uint32_t(tried));
        CHECK_EQ(m.memory.get(kStack - 12, 4), address);
        CHECK_EQ(m.memory.get(kStack - 8, 2), uint32_t(word));
        CHECK_EQ(m.memory.get(kStack - 6, 2), uint32_t(sr));
        CHECK(m.memory.get(kStack - 4, 4) >= kCode + 2 && m.memory.get(kStack - 4, 4) <= kCode + 10);                                   // the manual: 2 to 10 behind the instruction
    };
    Machine read;                                                   // move.w (a0),d0
    read.r.a[0] = 0x9001;
    CHECK_EQ(read.run({0x3010}), 50 + 8);
    check(read, 0x15, 0x9001, 0x3010, 0x2700);                      // read, supervisor, data
    CHECK_EQ(read.r.d[0], 0u);

    Machine write;                                                  // move.l d0,(a0), for the user
    write.user();
    write.r.sr = 0;
    write.r.a[0] = 0xAB009001;
    write.memory.logs = true;
    write.run({0x2080});
    check(write, 0x01, 0xAB009001, 0x2080, 0);
    for (const Access& access : write.memory.log) CHECK(access.address != 0x9000 && access.address != 0x9001 && access.address != 0x9002);

    Machine byte;                                                   // a byte may be anywhere
    byte.r.a[0] = 0x9001;
    byte.memory.put(0x9001, 0x42, 1);
    byte.run({0x1010});
    CHECK_EQ(byte.r.d[0], 0x42u);

    Machine jump;                                                   // jmp (a0): the program's memory
    jump.r.a[0] = 0x3001;
    jump.run({0x4ED0});
    check(jump, 0x16, 0x3001, 0x4ED0, 0x2700);

    Machine relative;                                               // move.w 1(pc),d0
    relative.run({0x303A, 0x0001});
    check(relative, 0x16, kCode + 3, 0x303A, 0x2700);

    Machine loaded;                                                 // registers from outside with an odd program counter
    loaded.r.pc = 0x3001;
    loaded.run({});
    CHECK_EQ(loaded.r.pc, handler(3));

    Machine traced;                                                 // it did not run to its end: no trace
    traced.r.sr = 0xA700;
    traced.r.a[0] = 0x9001;
    traced.run({0x3010}, 2);
    CHECK_EQ(traced.r.pc, handler(3));

    // The vector of a trap is odd: an error while an exception is entered, which bit 3 says.
    Machine vector;
    vector.memory.vector(32, 0x3001);
    vector.run({0x4E40});
    CHECK_EQ(vector.r.pc, handler(3));
    CHECK_EQ(vector.r.a[7], kStack - 6 - 14);
    CHECK_EQ(vector.memory.get(kStack - 20, 2) & 0x1F, 0x1Eu);
    CHECK_EQ(vector.memory.get(kStack - 18, 4), 0x3001u);
}

// Without a stack the frame cannot be written, and the processor halts until it is reset.
TEST_CASE(halting) {
    Machine m;
    m.r.a[7] = 0x7001;
    m.memory.logs = true;
    m.cpu.set_registers(m.r);
    m.memory.words(kCode, {0x4E40});
    m.cpu.run(200);
    CHECK(m.cpu.state() == State::halted);
    for (const Access& access : m.memory.log) CHECK(access.kind == 'r');
    m.memory.log.clear();
    CHECK_EQ(m.cpu.run(500), 500);
    m.cpu.set_interrupt(7);
    CHECK_EQ(m.cpu.run(500), 500);
    CHECK(m.memory.log.empty());
    m.memory.put(0, 0x6000, 4);
    m.memory.put(4, kCode, 4);
    m.memory.words(kCode, {0x4E71});
    m.cpu.set_interrupt(0);
    m.cpu.reset();
    CHECK(m.cpu.state() == State::running);
    CHECK_EQ(m.cpu.registers().a[7], 0x6000u);

    Machine odd;                                                    // the vector of the address error is odd itself
    odd.memory.vector(3, 0x3001);
    odd.r.a[0] = 1;
    odd.run({0x3010});
    CHECK(odd.cpu.state() == State::halted);
    odd.memory.put(4, 0x1001, 4);                                   // and here the start address
    odd.cpu.reset();
    CHECK(odd.cpu.state() == State::halted);
    odd.cpu.set_registers(Registers{});
    CHECK(odd.cpu.state() == State::running);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(traps);
    RUN(refused_words);
    RUN(division_by_zero);
    RUN(bounds);
    RUN(the_user_and_the_supervisor);
    RUN(the_status_register);
    RUN(calls);
    RUN(conditions);
    RUN(tracing);
    RUN(address_errors);
    RUN(halting);
TEST_MAIN_END
