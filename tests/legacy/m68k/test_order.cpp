// The accesses that a device sees, in their order: a register that a read changes, or that acts when its second half is written, tells the difference. From the manual's tables of accesses and the sequences that others measured.
#include "m68k_support.hpp"

using namespace m68k_test;

namespace {

constexpr uint32_t A = 0x9000, B = 0x9100;

Access r8(uint32_t address, uint32_t value) { return {'r', address, 1, value}; }
Access r16(uint32_t address, uint32_t value) { return {'r', address, 2, value}; }
Access w8(uint32_t address, uint32_t value) { return {'w', address, 1, value}; }
Access w16(uint32_t address, uint32_t value) { return {'w', address, 2, value}; }

// a0 = 9000, a1 = 9100, d0 = 00010002, d1 = 0A0B0C0D; the memory at 9000 has 1111 2222 3333 4444, at 9100 5555 6666 7777 8888. The reads of the program itself are left out.
void sees(const char* name, const Words& program, const std::vector<Access>& expected) {
    Machine m;
    m.memory.words(A, {0x1111, 0x2222, 0x3333, 0x4444});
    m.memory.words(B, {0x5555, 0x6666, 0x7777, 0x8888});
    m.r.a[0] = A;
    m.r.a[1] = B;
    m.r.d[0] = 0x00010002;
    m.r.d[1] = 0x0A0B0C0D;
    m.memory.logs = true;
    m.run(program);
    std::vector<Access> seen;
    for (const Access& access : m.memory.log) if (access.address < kCode || access.address >= kCode + 16) seen.push_back(access);
    const bool same = seen == expected;
    CHECK(same);
    if (same) return;
    std::printf("  %s\n", name);
    for (const Access& access : seen) std::printf("    %c%u %06X %04X\n", access.kind, access.bytes * 8, unsigned(access.address), unsigned(access.value));
}

TEST_CASE(long_words) {
    sees("move.l (a0),d2", move(4, at(0), d(2)), {r16(A, 0x1111), r16(A + 2, 0x2222)});
    sees("move.l d1,(a0)", move(4, d(1), at(0)), {w16(A, 0x0A0B), w16(A + 2, 0x0C0D)});
    sees("move.l (a0)+,(a1)+", move(4, after(0), after(1)), {r16(A, 0x1111), r16(A + 2, 0x2222), w16(B, 0x1111), w16(B + 2, 0x2222)});
    sees("move.l d1,$9000.l", move(4, d(1), longer(A)), {w16(A, 0x0A0B), w16(A + 2, 0x0C0D)});
    sees("move.l -(a1),d2", move(4, before(1), d(2)), {r16(B - 4, 0), r16(B - 2, 0)});
    // Counting down, and writing back what was read: the lower half first.
    sees("move.l d1,-(a1)", move(4, d(1), before(1)), {w16(B - 2, 0x0C0D), w16(B - 4, 0x0A0B)});
    sees("add.l d0,(a0)", op(0xD180, at(0)), {r16(A, 0x1111), r16(A + 2, 0x2222), w16(A + 2, 0x2224), w16(A, 0x1112)});
    sees("addq.l #1,(a0)", op(0x5280, at(0)), {r16(A, 0x1111), r16(A + 2, 0x2222), w16(A + 2, 0x2223), w16(A, 0x1111)});
    sees("ori.l #,(a0)", op(0x0080, at(0), {0x8000, 0x0001}), {r16(A, 0x1111), r16(A + 2, 0x2222), w16(A + 2, 0x2223), w16(A, 0x9111)});
    sees("not.l (a0)", op(0x4680, at(0)), {r16(A, 0x1111), r16(A + 2, 0x2222), w16(A + 2, 0xDDDD), w16(A, 0xEEEE)});
    sees("addx.l -(a0),-(a1)", {0xD388}, {r16(A - 2, 0), r16(A - 4, 0), r16(B - 2, 0), r16(B - 4, 0), w16(B - 2, 0), w16(B - 4, 0)});
    sees("cmpm.l (a0)+,(a1)+", {0xB388}, {r16(A, 0x1111), r16(A + 2, 0x2222), r16(B, 0x5555), r16(B + 2, 0x6666)});
}

TEST_CASE(reads_that_nobody_asked_for) {
    sees("clr.w (a0)", op(0x4240, at(0)), {r16(A, 0x1111), w16(A, 0)});
    sees("clr.b (a0)", op(0x4200, at(0)), {r8(A, 0x11), w8(A, 0)});
    sees("clr.l (a0)", op(0x4280, at(0)), {r16(A, 0x1111), r16(A + 2, 0x2222), w16(A + 2, 0), w16(A, 0)});
    sees("st (a0)", op(0x50C0, at(0)), {r8(A, 0x11), w8(A, 0xFF)});
    sees("move sr,(a0)", op(0x40C0, at(0)), {r16(A, 0x1111), w16(A, 0x2700)});
    sees("cmpi.w #,(a0)", op(0x0C40, at(0), {0x1111}), {r16(A, 0x1111)});
    sees("movem.w (a0),d2/a2", op(0x4C90, at(0), {0x0404}), {r16(A, 0x1111), r16(A + 2, 0x2222), r16(A + 4, 0x3333)});                    // one word more than the list
    sees("movem.l (a0)+,d2", op(0x4CC0, after(0), {0x0004}), {r16(A, 0x1111), r16(A + 2, 0x2222), r16(A + 4, 0x3333)});
}

TEST_CASE(bytes) {
    sees("move.b (a0)+,1(a1)", move(1, after(0), at(1, 1)), {r8(A, 0x11), w8(B + 1, 0x11)});
    sees("tas (a0)", op(0x4AC0, at(0)), {r8(A, 0x11), w8(A, 0x91)});
    sees("bset #7,(a0)", op(0x08C0, at(0), {7}), {r8(A, 0x11), w8(A, 0x91)});
    sees("btst #7,(a0)", op(0x0800, at(0), {7}), {r8(A, 0x11)});
    sees("movep.w d1,1(a0)", {0x0388, 0x0001}, {w8(A + 1, 0x0C), w8(A + 3, 0x0D)});
    sees("movep.l d1,0(a0)", {0x03C8, 0x0000}, {w8(A, 0x0A), w8(A + 2, 0x0B), w8(A + 4, 0x0C), w8(A + 6, 0x0D)});
    sees("movep.w 0(a0),d2", {0x0508, 0x0000}, {r8(A, 0x11), r8(A + 2, 0x22)});
    sees("movep.l 1(a0),d2", {0x0548, 0x0001}, {r8(A + 1, 0x11), r8(A + 3, 0x22), r8(A + 5, 0x33), r8(A + 7, 0x44)});
}

TEST_CASE(many_registers) {
    // d0, d1 and a0, upwards and downwards: the memory looks the same.
    sees("movem.l d0-d1/a0,(a1)", op(0x48C0, at(1), {0x0103}), {w16(B, 1), w16(B + 2, 2), w16(B + 4, 0x0A0B), w16(B + 6, 0x0C0D), w16(B + 8, 0), w16(B + 10, 0x9000)});
    sees("movem.l d0-d1/a0,-(a1)", op(0x48C0, before(1), {0xC080}), {w16(B - 2, 0x9000), w16(B - 4, 0), w16(B - 6, 0x0C0D), w16(B - 8, 0x0A0B), w16(B - 10, 2), w16(B - 12, 1)});
    sees("movem.w d0-d1/a1,-(a1)", op(0x4880, before(1), {0xC040}), {w16(B - 2, 0x9100), w16(B - 4, 0x0C0D), w16(B - 6, 2)});

    Machine m;                                                      // words become long ones with their sign, address registers too; the register that counts ends behind the last
    m.memory.words(A, {0x8001, 0x7FFF, 0xFFFE, 0x1234});
    m.r.a[0] = A;
    CHECK_EQ(m.run(op(0x4C80, after(0), {0x0305})), 12 + 4 * 4);    // d0, d2, a0, a1
    CHECK_EQ(m.r.d[0], 0xFFFF8001u);
    CHECK_EQ(m.r.d[2], 0x00007FFFu);
    CHECK_EQ(m.r.a[1], 0x00001234u);
    CHECK_EQ(m.r.a[0], A + 8);
    m.r.pc = kCode;
    m.r.a[0] = A;
    m.run(op(0x4C80, at(0), {0x0300}));                             // without counting it is loaded
    CHECK_EQ(m.r.a[0], 0xFFFF8001u);
    CHECK_EQ(m.r.a[1], 0x00007FFFu);
    m.r.pc = kCode;
    m.r.sr = 0x271F;
    CHECK_EQ(m.run(op(0x48C0, before(7), {0x0000})), 8);            // an empty list
    CHECK_EQ(m.r.a[7], kStack);
    CHECK_EQ(m.r.sr, 0x271F);
}

TEST_CASE(the_stack) {
    constexpr uint32_t S = kStack;
    sees("pea (a0)", op(0x4840, at(0)), {w16(S - 4, 0), w16(S - 2, 0x9000)});
    sees("bsr.b *+18", {0x6110}, {w16(S - 4, 0), w16(S - 2, 0x1002)});
    sees("jsr (a0)", op(0x4E80, at(0)), {w16(S - 4, 0), w16(S - 2, 0x1002)});
    sees("link a0,#0", {0x4E50, 0}, {w16(S - 4, 0), w16(S - 2, 0x9000)});
    sees("rts", {0x4E75}, {r16(S, 0), r16(S + 2, 0)});
    sees("rte", {0x4E73}, {r16(S, 0), r16(S + 2, 0), r16(S + 4, 0)});
    // An exception writes the lower half of the program counter, the status register, the upper half.
    sees("trap #2", {0x4E42}, {w16(S - 2, 0x1002), w16(S - 6, 0x2700), w16(S - 4, 0), r16(34 * 4, 0), r16(34 * 4 + 2, handler(34))});
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(long_words);
    RUN(reads_that_nobody_asked_for);
    RUN(bytes);
    RUN(many_registers);
    RUN(the_stack);
TEST_MAIN_END
