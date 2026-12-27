// The twelve addressing modes, as source and as destination, in each size: which address, what happens to the register, where the program goes on. The addresses are worked out by hand.
#include "m68k_support.hpp"

using namespace m68k_test;

namespace {

struct Mode {
    const char* name;
    Ea ea;
    uint32_t address;                                               // of the operand
    int moves;                                                      // the register: +1 size after, -1 size before
    bool alterable;
};
constexpr unsigned kReg = 3;
constexpr uint32_t kBase = 0x9000;

std::vector<Mode> modes(unsigned size) {
    const uint32_t code = kCode + 2;                                // the word after the instruction: what a displacement from the program counter is counted from
    return {
        {"(An)", at(kReg), kBase, 0, true},
        {"(An)+", after(kReg), kBase, 1, true},
        {"-(An)", before(kReg), kBase - size, -1, true},
        {"d16(An)", at(kReg, 0x124), 0x9124, 0, true},
        {"d16(An), backwards", at(kReg, -0x7000), 0x2000, 0, true},
        {"d8(An,Dn.w)", at(kReg, 4, false, 0x10), 0x9000 + 0x10 - 0x100, 0, true},                                                       // d4 = 0001FF00: as a word -100
        {"d8(An,Dn.l)", at(kReg, 4, true, -2), 0x9000 + 0x1FF00 - 2, 0, true},
        {"d8(An,An.w)", at(kReg, 8 + 5, false, 0x7E), 0x9000 + 0x4000 + 0x7E, 0, true},                                                   // a5 = FFFC4000
        {"d8(An,An.l)", at(kReg, 8 + 6, true, -0x80), 0x9000 + 0x300 - 0x80, 0, true},                                                   // a6 = 00000300
        {"xxx.w", shorter(0x2468), 0x2468, 0, true},
        {"xxx.w, the upper end", shorter(0x9ABC), 0xFF9ABC, 0, true},
        {"xxx.l", longer(0x00123456), 0x123456, 0, true},
        {"xxx.l, 32 bits of which 24 leave the chip", longer(0xAB0A0008), 0x0A0008, 0, true},
        {"d16(PC)", counter(0x0800), code + 0x0800, 0, false},
        {"d16(PC), backwards", counter(-0x0400), code - 0x0400, 0, false},
        {"d8(PC,Dn.w)", counter(4, false, 0x20), code + 0x20 - 0x100, 0, false},
        {"d8(PC,An.l)", counter(8 + 6, true, 0x7E), code + 0x7E + 0x300, 0, false},
    };
}

void prepare(Machine& m) {
    for (unsigned i = 0; i < 8; ++i) m.r.d[i] = 0xD0D0D0D0 + i;
    m.r.d[4] = 0x0001FF00;
    m.r.a[kReg] = kBase;
    m.r.a[5] = 0xFFFC4000;
    m.r.a[6] = 0x00000300;
}

uint32_t cut(uint32_t value, unsigned size) { return size == 4 ? value : value & ((1u << 8 * size) - 1); }

TEST_CASE(sources) {
    for (unsigned size : {1u, 2u, 4u}) {
        for (const Mode& mode : modes(size)) {
            Machine m;
            prepare(m);
            m.memory.put(mode.address, 0x81A2C3E4, 4);
            const uint32_t value = 0x81A2C3E4u >> (32 - 8 * size);
            const Registers was = m.r;
            const Words program = move(size, mode.ea, d(0));
            m.run(program);
            if (m.r.d[0] != ((was.d[0] & ~cut(0xFFFFFFFF, size)) | value)) std::printf("  %s, %u bytes: d0 = %08X\n", mode.name, size, unsigned(m.r.d[0]));
            CHECK_EQ(m.r.d[0], (was.d[0] & ~cut(0xFFFFFFFF, size)) | value);
            CHECK_EQ(m.r.a[kReg], uint32_t(kBase + mode.moves * int(size)));
            CHECK_EQ(m.r.pc, uint32_t(kCode + 2 * program.size()));
            CHECK_EQ(m.r.sr, 0x2700 | N);                          // the operand is negative in every size
            for (unsigned i = 0; i < 8; ++i) if (i != kReg) CHECK_EQ(m.r.a[i], was.a[i]);
            for (unsigned i = 1; i < 8; ++i) CHECK_EQ(m.r.d[i], was.d[i]);

            if (size == 1) continue;                               // movea: the whole register, a word with its sign, no flags
            Machine q;
            prepare(q);
            q.r.sr |= V | C | Z | X;
            q.memory.put(mode.address, 0x81A2C3E4, 4);
            q.run(move(size, mode.ea, a(2)));
            CHECK_EQ(q.r.a[2], size == 2 ? 0xFFFF81A2u : 0x81A2C3E4u);
            CHECK_EQ(q.r.sr, 0x2700 | V | C | Z | X);
        }
    }
}

TEST_CASE(destinations) {
    for (unsigned size : {1u, 2u, 4u}) {
        for (const Mode& mode : modes(size)) {
            const Words program = move(size, d(1), mode.ea);
            Machine m;
            prepare(m);
            const uint32_t before_it = m.memory.get(mode.address - 4, 4), behind = m.memory.get(mode.address + size, 4);
            m.run(program);
            if (!mode.alterable) {
                CHECK_EQ(m.r.pc, handler(4));                      // relative to the program counter nothing can be written
                continue;
            }
            if (m.memory.get(mode.address, size) != cut(0xD0D0D0D1, size)) std::printf("  %s, %u bytes\n", mode.name, size);
            CHECK_EQ(m.memory.get(mode.address, size), cut(0xD0D0D0D1, size));
            CHECK_EQ(m.memory.get(mode.address - 4, 4), before_it);
            CHECK_EQ(m.memory.get(mode.address + size, 4), behind);
            CHECK_EQ(m.r.a[kReg], uint32_t(kBase + mode.moves * int(size)));
            CHECK_EQ(m.r.pc, uint32_t(kCode + 2 * program.size()));

            // Read, change and write back, from the same address.
            Machine q;
            prepare(q);
            q.memory.put(mode.address, 0, 4);
            q.run(op(0x5000 | 3 << 9 | bits_of(size), mode.ea));                                                                          // addq #3,<ea>
            CHECK_EQ(q.memory.get(mode.address, size), 3u);
            CHECK_EQ(q.memory.get(mode.address + size, 4), size == 4 ? behind : 0u);
            CHECK_EQ(q.r.a[kReg], uint32_t(kBase + mode.moves * int(size)));
        }
    }
}

TEST_CASE(registers_and_immediates) {
    Machine m;
    prepare(m);
    m.run(move(4, number(0x12345678, 4), d(2)));
    CHECK_EQ(m.r.d[2], 0x12345678u);
    CHECK_EQ(m.r.pc, kCode + 6);
    m.r.pc = kCode;
    m.run(move(2, number(0x9ABC, 2), d(2)));
    CHECK_EQ(m.r.d[2], 0x12349ABCu);
    CHECK_EQ(m.r.pc, kCode + 4);
    m.r.pc = kCode;
    m.run(move(1, number(0xEF, 1), d(2)));                          // a whole word in the program, of which the lower byte counts
    CHECK_EQ(m.r.d[2], 0x12349AEFu);
    CHECK_EQ(m.r.pc, kCode + 4);
    m.r.pc = kCode;
    m.run(move(2, a(5), d(2)));
    CHECK_EQ(m.r.d[2], 0x12344000u);
    m.r.pc = kCode;
    m.run(move(4, d(4), a(1)));
    CHECK_EQ(m.r.a[1], 0x0001FF00u);
    m.r.pc = kCode;
    m.run(move(1, a(1), d(2)));                                     // an address register has no bytes
    CHECK_EQ(m.r.pc, handler(4));
}

// The stack pointer stays even: a byte takes two.
TEST_CASE(bytes_on_the_stack) {
    Machine m;
    m.r.d[0] = 0x77;
    m.run(move(1, d(0), before(7)));
    CHECK_EQ(m.r.a[7], kStack - 2);
    CHECK_EQ(m.memory.get(kStack - 2, 2), 0x7700u);
    m.r.pc = kCode;
    m.run(move(1, after(7), d(1)));
    CHECK_EQ(m.r.a[7], kStack);
    CHECK_EQ(m.r.d[1], 0x77u);
    m.r.pc = kCode;
    m.r.a[6] = 0x9001;
    m.run(move(1, d(0), before(6)));                                // any other register counts one
    CHECK_EQ(m.r.a[6], 0x9000u);
    CHECK_EQ(m.memory.get(0x9000, 1), 0x77u);
}

// The same register twice in one instruction.
TEST_CASE(one_register_for_both) {
    Machine m;
    m.memory.words(0x9000, {0x1111, 0x2222, 0x3333, 0x9010});
    m.r.a[0] = 0x9000;
    m.run(move(2, after(0), after(0)));
    CHECK_EQ(m.r.a[0], 0x9004u);
    CHECK_EQ(m.memory.get(0x9002, 2), 0x1111u);
    m.r.pc = kCode;
    m.run(move(4, after(0), a(0)));                                 // what was loaded stays
    CHECK_EQ(m.r.a[0], 0x33339010u);
    m.r.pc = kCode;
    m.r.a[0] = 0x9010;
    m.run(move(4, a(0), before(0)));                                // the register as it was
    CHECK_EQ(m.memory.get(0x900C, 4), 0x9010u);
    CHECK_EQ(m.r.a[0], 0x900Cu);
    m.r.pc = kCode;
    m.r.a[0] = 0x9000;
    m.run(op(0xD0C0, after(0)));                                    // adda.w (a0)+,a0
    CHECK_EQ(m.r.a[0], 0x9002u + 0x1111u);
}

TEST_CASE(addresses_themselves) {
    for (const Mode& mode : modes(4)) {
        const bool control = mode.moves == 0;
        Machine m;
        prepare(m);
        m.run(op(0x43C0, mode.ea));                                 // lea <ea>,a1
        if (!control) {
            CHECK_EQ(m.r.pc, handler(4));
            continue;
        }
        CHECK_EQ(m.r.a[1] & 0xFFFFFF, mode.address);
        CHECK_EQ(m.r.sr, 0x2700);
        Machine q;
        prepare(q);
        q.run(op(0x4840, mode.ea));                                 // pea
        CHECK_EQ(q.r.a[7], kStack - 4);
        CHECK_EQ(q.memory.get(kStack - 4, 4), m.r.a[1]);
        Machine j;
        prepare(j);
        const Words jump = op(0x4EC0, mode.ea);
        j.run(jump);
        CHECK_EQ(j.r.pc, m.r.a[1]);
        Machine s;
        prepare(s);
        s.run(op(0x4E80, mode.ea));                                 // jsr
        CHECK_EQ(s.r.pc, m.r.a[1]);
        CHECK_EQ(s.memory.get(kStack - 4, 4), uint32_t(kCode + 2 * jump.size()));
    }
    Machine m;
    m.run(op(0x43C0, longer(0xAB0A0008)));
    CHECK_EQ(m.r.a[1], 0xAB0A0008u);                                // the register has all 32 bits
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(sources);
    RUN(destinations);
    RUN(registers_and_immediates);
    RUN(bytes_on_the_stack);
    RUN(one_register_for_both);
    RUN(addresses_themselves);
TEST_MAIN_END
