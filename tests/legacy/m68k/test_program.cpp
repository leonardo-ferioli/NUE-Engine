// Whole programs: the one that the Saturn's end-to-end guest uploads, a sound driver in small with an interrupt and calls, a board whose RESET resets the processor, a program that runs in slices, two processors.
#include "m68k_support.hpp"

using namespace m68k_test;

namespace {

// 26 bytes: lea $100000,a0; move.w #$1234,$1000.w; move.w #$20,$42A(a0); move.w #$20,$42C(a0); bra.s *
const Words kFirst = {0x41F9, 0x0010, 0x0000, 0x31FC, 0x1234, 0x1000, 0x317C, 0x0020, 0x042A, 0x317C, 0x0020, 0x042C, 0x60FE};

TEST_CASE(the_guests_program) {
    CHECK_EQ(kFirst.size() * 2, size_t(26));
    CHECK(kFirst == Words({0x41F9, 0x0010, 0x0000}) + move(2, number(0x1234, 2), shorter(0x1000)) + move(2, number(0x20, 2), at(0, 0x42A)) + move(2, number(0x20, 2), at(0, 0x42C)) + Words{0x60FE});
    Memory memory;
    memory.put(0, 0x7FFF0, 4);
    memory.put(4, 0x400, 4);
    memory.words(0x400, kFirst);
    M68000 cpu(memory);
    CHECK(cpu.state() == State::halted);                           // nobody has released its reset
    CHECK_EQ(cpu.run(1000), 1000);
    CHECK(memory.log.empty());
    cpu.reset();
    CHECK(cpu.state() == State::running);
    CHECK_EQ(cpu.registers().pc, 0x400u);
    CHECK_EQ(cpu.registers().a[7], 0x7FFF0u);
    CHECK_EQ(cpu.registers().ssp, 0x7FFF0u);
    CHECK_EQ(cpu.registers().sr, 0x2700);
    memory.logs = true;
    // Reset 40, lea 12, move #,xxx.w 16, move #,d16(An) 16 twice: 100 to the last write. A branch to itself 10.
    CHECK_EQ(cpu.run(100), 100);
    CHECK_EQ(cpu.clocks(), 100);
    CHECK_EQ(cpu.registers().pc, 0x418u);
    CHECK_EQ(memory.get(0x1000, 2), 0x1234u);
    CHECK_EQ(memory.get(0x10042A, 2), 0x20u);
    CHECK_EQ(memory.get(0x10042C, 2), 0x20u);
    std::vector<Access> writes;
    for (const Access& access : memory.log) if (access.kind == 'w') writes.push_back(access);
    CHECK(writes == std::vector<Access>({{'w', 0x1000, 2, 0x1234}, {'w', 0x10042A, 2, 0x20}, {'w', 0x10042C, 2, 0x20}}));
    CHECK_EQ(cpu.run(95), 100);                                     // ten branches: none is cut
    CHECK_EQ(cpu.run(0), 0);
    CHECK_EQ(cpu.registers().pc, 0x418u);
}

// A driver as sound programs are written: a timer's interrupt counts and starts a routine that walks over a table of voices; the main loop waits for a command in memory, works and answers.
constexpr uint32_t kCommand = 0x2000, kAnswer = 0x2002, kTicks = 0x2004, kVoices = 0x3000, kTimer = 0x100000;
struct Board : Memory {
    M68000* cpu = nullptr;
    int acknowledged = 0;
    void write16(uint32_t address, uint16_t value) override {
        Memory::write16(address, value);
        if (address == kTimer) { ++acknowledged; cpu->set_interrupt(0); }
    }
};

void load_driver(Memory& memory) {
    memory.put(0, 0x7000, 4);
    memory.put(4, 0x400, 4);
    memory.vector(24 + 2, 0x500);
    // 400: lea $3000.w,a5; move #$2000,sr;
    // 408: wait: move.w $2000.w,d0; beq wait;           40E: bsr $480; move.w d0,$2002.w; clr.w $2000.w; bra wait
    memory.words(0x400, {0x4BF8, 0x3000, 0x46FC, 0x2000, 0x3038, 0x2000, 0x67FA, 0x6100, 0x0070, 0x31C0, 0x2002, 0x4278, 0x2000, 0x60EC});
    // 480: the sum of 1 to d0: moveq #0,d1; subq.w #1,d0; add.w d0,d1; addq.w #1,d1; dbra d0,484; move.w d1,d0; rts
    memory.words(0x480, {0x7200, 0x5340, 0xD240, 0x5241, 0x51C8, 0xFFFA, 0x3001, 0x4E75});
    // 500: movem.l d0-d1/a0,-(sp); addq.l #1,$2004.w; movea.l a5,a0; moveq #3,d0; 50C: move.w (a0),d1; add.w 2(a0),d1; move.w d1,(a0); addq.l #4,a0; dbra d0,50C; move.w #1,$100000; movem.l (sp)+,d0-d1/a0; rte
    memory.words(0x500, {0x48E7, 0xC080, 0x52B8, 0x2004, 0x204D, 0x7003, 0x3210, 0xD268, 0x0002, 0x3081, 0x5888, 0x51C8, 0xFFF4, 0x33FC, 0x0001, 0x0010, 0x0000, 0x4CDF, 0x0103, 0x4E73});
    for (int i = 0; i < 4; ++i) memory.words(kVoices + 4 * i, {uint16_t(0x100 * i), uint16_t(i + 1)});
}

TEST_CASE(a_driver) {
    Board board;
    load_driver(board);
    M68000 cpu(board);
    board.cpu = &cpu;
    cpu.reset();
    int commands = 0;
    for (int tick = 1; tick <= 200; ++tick) {
        if (tick % 20 == 0) {
            if (commands) CHECK_EQ(board.get(kAnswer, 2), uint32_t(commands * (commands + 1) / 2));
            ++commands;
            board.put(kCommand, uint32_t(commands), 2);
        }
        cpu.set_interrupt(2);
        cpu.run(256 * 4);
        CHECK_EQ(board.get(kTicks, 4), uint32_t(tick));
        CHECK_EQ(board.acknowledged, tick);
        for (int i = 0; i < 4; ++i) CHECK_EQ(board.get(kVoices + 4 * i, 2), uint32_t(0x100 * i + (i + 1) * tick));
    }
    CHECK_EQ(commands, 10);
    CHECK_EQ(cpu.registers().ssp, 0x7000u);
    CHECK_EQ(cpu.registers().a[5], kVoices);
}

// The Saturn's sound board: the line of RESET is the processor's own.
struct Restarting : Memory {
    M68000* cpu = nullptr;
    void reset_instruction() override { ++resets; cpu->reset(); }
    int resets = 0;
};
TEST_CASE(reset_restarts_the_processor) {
    Restarting board;
    M68000 cpu(board);
    board.cpu = &cpu;
    board.put(0, 0x6000, 4);
    board.put(4, 0x400, 4);
    board.words(0x400, {0x5279, 0x0000, 0x2000, 0x46FC, 0x2300, 0x3F00, 0x4E70, 0x4E71});                                    // addq.w #1,$2000; move #$2300,sr; move.w d0,-(sp); reset; nop
    cpu.reset();
    // 40; addq.w #,xxx.l 8+12; move #,sr 12+4; move.w dn,-(an) 8; reset 132, and 40 for starting again
    CHECK_EQ(cpu.run(40 + 20 + 16 + 8 + 1), 40 + 20 + 16 + 8 + 132 + 40);
    CHECK_EQ(board.resets, 1);
    CHECK_EQ(cpu.registers().pc, 0x400u);
    CHECK_EQ(cpu.registers().sr, 0x2700);
    CHECK_EQ(cpu.registers().a[7], 0x6000u);
    CHECK_EQ(board.get(0x2000, 2), 1u);
    cpu.run(20);
    CHECK_EQ(board.get(0x2000, 2), 2u);

    // On another board it is only a line, and the program goes on.
    Machine m;
    CHECK_EQ(m.run({0x4E70}), 132);
    CHECK_EQ(m.r.pc, kCode + 2);
}

// The same program in one go, in slices of any length, and beside another processor: the same end at the same time.
struct Pair { Board board; M68000 cpu{board}; Pair() { board.cpu = &cpu; load_driver(board); } };
void same(Pair& one, Pair& two) {
    const Registers r = one.cpu.registers(), s = two.cpu.registers();
    for (int i = 0; i < 8; ++i) {
        CHECK_EQ(r.d[i], s.d[i]);
        CHECK_EQ(r.a[i], s.a[i]);
    }
    CHECK_EQ(r.pc, s.pc);
    CHECK_EQ(r.sr, s.sr);
    CHECK_EQ(r.usp, s.usp);
    CHECK(one.board.bytes == two.board.bytes);
}
TEST_CASE(two_processors_in_turns) {
    Pair alone, first, second;
    for (Pair* p : {&alone, &first, &second}) {
        p->board.put(kCommand, p == &second ? 900 : 1000, 2);
        p->cpu.reset();
    }
    const int total = alone.cpu.run(60000);
    int one = 0, two = 0;
    unsigned chance = 1;
    while (one < 60000) {
        chance = chance * 1103515245 + 12345;
        int slice = int(chance >> 16) % 300 + 1;
        if (slice > 60000 - one) slice = 60000 - one;
        one += first.cpu.run(slice);
        two += second.cpu.run(int(chance >> 8) % 500 + 1);
    }
    CHECK_EQ(one, total);
    same(alone, first);
    CHECK_EQ(first.board.get(kAnswer, 2), uint32_t(1000 * 1001 / 2) & 0xFFFF);
    CHECK_EQ(second.board.get(kAnswer, 2), uint32_t(900 * 901 / 2) & 0xFFFF);
    CHECK(two > 0);
}

// A bus function can end the run: the instruction finishes. It can see the time.
struct Ending : Memory {
    M68000* cpu = nullptr;
    int when = -1;
    void write16(uint32_t address, uint16_t value) override {
        Memory::write16(address, value);
        if (address == 0x2000) { when = cpu->clocks(); cpu->end_run(); }
    }
};
TEST_CASE(a_device_ends_the_run) {
    Ending board;
    M68000 cpu(board);
    board.cpu = &cpu;
    Registers r;
    r.sr = 0x2700;
    r.pc = 0x400;
    r.a[0] = 0x2000;
    r.d[0] = 0x11112222;
    board.words(0x400, {0x4E71, 0x4E71, 0x2080, 0x4E71, 0x4E71});  // nop; nop; move.l d0,(a0); nop
    cpu.set_registers(r);
    CHECK_EQ(cpu.run(1000), 4 + 4 + 12);
    CHECK_EQ(board.when, 4 + 4 + 8);                               // the instruction's own word and the upper half
    CHECK_EQ(board.get(0x2000, 4), 0x11112222u);
    CHECK_EQ(cpu.registers().pc, 0x406u);
    CHECK_EQ(cpu.run(8), 8);
    CHECK_EQ(cpu.registers().pc, 0x40Au);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(the_guests_program);
    RUN(a_driver);
    RUN(reset_restarts_the_processor);
    RUN(two_processors_in_turns);
    RUN(a_device_ends_the_run);
TEST_MAIN_END
