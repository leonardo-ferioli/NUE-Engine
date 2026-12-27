// What the instructions compute, against a second model: numbers of 64 bits with and without a sign, digits, single bits. Every pair of values at the edges of each size and thousands by chance, with X set and clear; each
// instruction between registers, and once more with its destination in memory, where other code runs.
#include "m68k_support.hpp"

using namespace m68k_test;

namespace {

struct Chance {
    uint64_t state = 0x9E3779B97F4A7C15u;
    uint32_t next() {
        state ^= state << 13; state ^= state >> 7; state ^= state << 17;
        return uint32_t(state >> 32);
    }
};

uint32_t part(uint32_t value, unsigned size) { return size == 4 ? value : value & ((1u << 8 * size) - 1); }
int64_t with_sign(uint32_t value, unsigned size) {
    const int64_t v = part(value, size), limit = int64_t(1) << (8 * size - 1);
    return v >= limit ? v - 2 * limit : v;
}
bool fits_in(int64_t value, unsigned size) { return value >= -(int64_t(1) << (8 * size - 1)) && value < int64_t(1) << (8 * size - 1); }
unsigned nz(uint32_t value, unsigned size) { return (with_sign(value, size) < 0 ? N : 0u) | (part(value, size) == 0 ? Z : 0u); }

struct Answer { uint32_t value; unsigned flags; };
using Model = Answer (*)(uint32_t to, uint32_t from, unsigned size, unsigned flags);                // `to`: the destination, `flags`: those before

Answer added(uint32_t to, uint32_t from, unsigned size, unsigned carry) {
    const uint64_t whole = uint64_t(part(to, size)) + part(from, size) + carry;
    const uint32_t value = part(uint32_t(whole), size);
    const bool c = whole >> (8 * size) != 0, v = !fits_in(with_sign(to, size) + with_sign(from, size) + carry, size);
    return {value, nz(value, size) | (c ? C | X : 0u) | (v ? V : 0u)};
}
Answer taken(uint32_t to, uint32_t from, unsigned size, unsigned borrow) {
    const int64_t whole = int64_t(part(to, size)) - int64_t(part(from, size)) - borrow;
    const uint32_t value = part(uint32_t(whole), size);
    return {value, nz(value, size) | (whole < 0 ? C | X : 0u) | (fits_in(with_sign(to, size) - with_sign(from, size) - borrow, size) ? 0u : V)};
}
Answer chained(Answer a, unsigned flags) {                          // Z is only ever cleared
    if (a.value == 0) a.flags = (a.flags & ~unsigned(Z)) | (flags & Z);
    return a;
}
Answer m_add(uint32_t to, uint32_t from, unsigned size, unsigned) { return added(to, from, size, 0); }
Answer m_sub(uint32_t to, uint32_t from, unsigned size, unsigned) { return taken(to, from, size, 0); }
Answer m_addx(uint32_t to, uint32_t from, unsigned size, unsigned flags) { return chained(added(to, from, size, flags & X ? 1 : 0), flags); }
Answer m_subx(uint32_t to, uint32_t from, unsigned size, unsigned flags) { return chained(taken(to, from, size, flags & X ? 1 : 0), flags); }
Answer m_cmp(uint32_t to, uint32_t from, unsigned size, unsigned flags) { return {part(to, size), (taken(to, from, size, 0).flags & ~unsigned(X)) | (flags & X)}; }
Answer logical(uint32_t value, unsigned size, unsigned flags) { return {part(value, size), nz(value, size) | (flags & X)}; }
Answer m_and(uint32_t to, uint32_t from, unsigned size, unsigned flags) { return logical(to & from, size, flags); }
Answer m_or(uint32_t to, uint32_t from, unsigned size, unsigned flags) { return logical(to | from, size, flags); }
Answer m_eor(uint32_t to, uint32_t from, unsigned size, unsigned flags) { return logical((to | from) - (to & from), size, flags); }
Answer m_neg(uint32_t to, uint32_t, unsigned size, unsigned) { return taken(0, to, size, 0); }
Answer m_negx(uint32_t to, uint32_t, unsigned size, unsigned flags) { return chained(taken(0, to, size, flags & X ? 1 : 0), flags); }
Answer m_not(uint32_t to, uint32_t, unsigned size, unsigned flags) { return logical(uint32_t(-1 - int64_t(to)), size, flags); }
Answer m_clr(uint32_t, uint32_t, unsigned size, unsigned flags) { return logical(0, size, flags); }
Answer m_tst(uint32_t to, uint32_t, unsigned size, unsigned flags) { return logical(to, size, flags); }

const std::vector<uint32_t>& values() {
    static const std::vector<uint32_t> list = [] {
        std::vector<uint32_t> v;
        for (uint32_t edge : {0u, 0x7Fu, 0x80u, 0xFFu, 0x7FFFu, 0x8000u, 0xFFFFu, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu, 0x55555555u}) for (uint32_t i = 0; i < 2; ++i) v.push_back(edge + i);
        return v;
    }();
    return list;
}

// Runs `program` with `to` in d1 and at 9100, `from` in d0 and at 9000 (behind which a0 and a1 stand), and compares the destination and the flags. X and the upper part of a register may not be touched for nothing.
struct Bench {
    Machine m;
    int bad = 0;
    void check(const char* name, const Words& program, bool memory, uint32_t to, uint32_t from, unsigned size, unsigned flags, Answer expected) {
        m.r.pc = kCode;
        m.r.sr = uint16_t(0x2700 | flags);
        m.r.d[0] = from;
        m.r.d[1] = to;
        m.r.a[0] = 0x9000 + size;
        m.r.a[1] = 0x9100 + size;
        m.r.a[2] = 0x9100;
        m.memory.put(0x9000, part(from, size), size);
        m.memory.put(0x9100, part(to, size), size);
        m.run(program);
        const uint32_t value = memory ? m.memory.get(0x9100, size) : part(m.r.d[1], size);
        const bool rest = memory || size == 4 || m.r.d[1] >> 8 * size == to >> 8 * size;
        ++nue_test::checks();
        if (value == expected.value && (m.r.sr & 0xFFu) == expected.flags && rest) return;
        ++nue_test::failures();
        if (++bad <= 20)
            std::printf("  FAIL %s.%u%s to %08X from %08X flags %02X: %08X %02X, expected %08X %02X\n", name, size, memory ? " in memory" : "", unsigned(to), unsigned(from), flags, unsigned(value), unsigned(m.r.sr & 0xFFu),
                        unsigned(expected.value), expected.flags);
    }
};

struct Instruction {
    const char* name;
    Model model;
    unsigned word;                  // without its size, which goes in bits 7 and 6
    Ea on_register, in_memory;      // what is added to it for d0,d1 and for the memory at 9100
    bool only_in_memory;            // the word is another one there
};

template <class Visit> void every_pair(Visit&& visit) {
    for (unsigned size : {1u, 2u, 4u}) {
        for (unsigned flags : {0u, unsigned(X), unsigned(Z), unsigned(X | Z | N | V | C)}) {
            for (uint32_t to : values()) for (uint32_t from : values()) visit(to, from, size, flags);
        }
        Chance chance;
        for (int i = 0; i < 2000; ++i) {
            const uint32_t to = chance.next(), from = chance.next();
            visit(to, from, size, chance.next() & 0x1F);
        }
    }
}

TEST_CASE(sums_and_logic) {
    constexpr bool kOnly = true;
    const Instruction list[] = {
        {"add", m_add, 0xD000 | 1 << 9, d(0), {}, false}, {"add to memory", m_add, 0xD100, {}, at(2), kOnly},                                 // add d0,d1; add d0,(a2)
        {"sub", m_sub, 0x9000 | 1 << 9, d(0), {}, false}, {"sub to memory", m_sub, 0x9100, {}, at(2), kOnly},
        {"and", m_and, 0xC000 | 1 << 9, d(0), {}, false}, {"and to memory", m_and, 0xC100, {}, at(2), kOnly},
        {"or", m_or, 0x8000 | 1 << 9, d(0), {}, false}, {"or to memory", m_or, 0x8100, {}, at(2), kOnly},
        {"eor", m_eor, 0xB100, d(1), at(2), false},
        {"cmp", m_cmp, 0xB000 | 1 << 9, d(0), {}, false}, {"cmpm", m_cmp, 0xB108 | 1 << 9, {}, {}, kOnly},                                    // cmpm (a0)+,(a1)+
        {"addx", m_addx, 0xD100 | 1 << 9, d(0), {}, false}, {"addx in memory", m_addx, 0xD108 | 1 << 9, {}, {}, kOnly},                      // addx -(a0),-(a1)
        {"subx", m_subx, 0x9100 | 1 << 9, d(0), {}, false}, {"subx in memory", m_subx, 0x9108 | 1 << 9, {}, {}, kOnly},
        {"neg", m_neg, 0x4400, d(1), at(2), false}, {"negx", m_negx, 0x4000, d(1), at(2), false}, {"not", m_not, 0x4600, d(1), at(2), false}, {"clr", m_clr, 0x4200, d(1), at(2), false}, {"tst", m_tst, 0x4A00, d(1), at(2), false},
    };
    Bench bench;
    for (const Instruction& i : list) {
        every_pair([&](uint32_t to, uint32_t from, unsigned size, unsigned flags) {
            const Answer expected = i.model(to, from, size, flags);
            const unsigned word = i.word | bits_of(size);
            if (!i.only_in_memory) bench.check(i.name, op(word, i.on_register), false, to, from, size, flags, expected);
            if (!i.only_in_memory && !i.in_memory.bits) return;
            if (i.model == m_cmp) {                                 // cmpm counts up: its registers begin at the operands
                bench.m.r.pc = kCode;
                bench.m.r.sr = uint16_t(0x2700 | flags);
                bench.m.r.a[0] = 0x9000;
                bench.m.r.a[1] = 0x9100;
                bench.m.memory.put(0x9000, part(from, size), size);
                bench.m.memory.put(0x9100, part(to, size), size);
                bench.m.run({uint16_t(word)});
                ++nue_test::checks();
                if ((bench.m.r.sr & 0xFFu) == expected.flags && bench.m.r.a[0] == 0x9000 + size && bench.m.r.a[1] == 0x9100 + size) return;
                ++nue_test::failures();
                if (++bench.bad <= 20) std::printf("  FAIL cmpm.%u of %08X and %08X: %02X, expected %02X\n", size, unsigned(to), unsigned(from), unsigned(bench.m.r.sr & 0xFFu), expected.flags);
                return;
            }
            bench.check(i.name, op(word, i.in_memory), true, to, from, size, flags, expected);
        });
    }
}

TEST_CASE(immediates) {
    struct { const char* name; Model model; unsigned word; } const list[] = {{"ori", m_or, 0x0000}, {"andi", m_and, 0x0200}, {"subi", m_sub, 0x0400}, {"addi", m_add, 0x0600}, {"eori", m_eor, 0x0A00}, {"cmpi", m_cmp, 0x0C00}};
    Bench bench;
    for (const auto& i : list) {
        every_pair([&](uint32_t to, uint32_t from, unsigned size, unsigned flags) {
            const Answer expected = i.model(to, from, size, flags);
            const Words immediate = number(from, size).words;
            bench.check(i.name, op(i.word | bits_of(size), d(1), immediate), false, to, from, size, flags, expected);
            bench.check(i.name, op(i.word | bits_of(size), at(2), immediate), true, to, from, size, flags, expected);
        });
    }
    // addq and subq: 1 to 8, and 8 is written 0.
    for (unsigned field = 0; field < 8; ++field) {
        const uint32_t number_ = field ? field : 8;
        for (unsigned size : {1u, 2u, 4u}) for (uint32_t to : values()) {
            bench.check("addq", op(0x5000 | field << 9 | bits_of(size), d(1)), false, to, 0, size, X, added(to, number_, size, 0));
            bench.check("subq", op(0x5100 | field << 9 | bits_of(size), d(1)), false, to, 0, size, X, taken(to, number_, size, 0));
            bench.check("subq", op(0x5100 | field << 9 | bits_of(size), at(2)), true, to, 0, size, X, taken(to, number_, size, 0));
        }
    }
    for (unsigned byte = 0; byte < 256; ++byte) {                   // moveq
        const uint32_t value = uint32_t(with_sign(byte, 1));
        bench.check("moveq", {uint16_t(0x7200 | byte)}, false, 0x12345678, 0, 4, X | V | C, {value, nz(value, 4) | X});
    }
}

// Address registers: whole, a word with its sign, no flags but those of the comparison, which is always one of 32 bits.
TEST_CASE(address_registers) {
    Machine m;
    Chance chance;
    for (int i = 0; i < 6000; ++i) {
        const bool edges = i < 22 * 22;
        const uint32_t to = edges ? values()[i / 22] : chance.next(), from = edges ? values()[i % 22] : chance.next();
        const uint32_t word = uint32_t(with_sign(from, 2));
        struct { unsigned word; uint32_t expected; } const list[] = {{0xD2C0, to + word}, {0xD3C0, to + from}, {0x92C0, to - word}, {0x93C0, to - from}, {0x5889, to + 4}, {0x5949, to - 4}, {0xB2C0, to}, {0xB3C0, to}};   // adda suba addq.l subq.w cmpa to a1
        for (const auto& c : list) {
            m.r.pc = kCode;
            m.r.d[0] = from;
            m.r.a[1] = to;
            const unsigned flags = chance.next() & 0x1F;
            m.r.sr = uint16_t(0x2700 | flags);
            m.run({uint16_t(c.word)});
            CHECK_EQ(m.r.a[1], c.expected);
            const unsigned after_it = c.word == 0xB2C0 ? m_cmp(to, word, 4, flags).flags : c.word == 0xB3C0 ? m_cmp(to, from, 4, flags).flags : flags;
            CHECK_EQ(m.r.sr & 0xFFu, after_it);
        }
    }
}

// Decimal numbers are added as numbers. For digits that are none the manual promises nothing, and only the flags N and V: the suites say what the chip does.
TEST_CASE(decimal_numbers) {
    Bench bench;
    const auto digits = [](unsigned number_) { return uint32_t(number_ / 10 % 10 * 16 + number_ % 10); };
    const auto run = [&](const char* name, const Words& program, bool memory, unsigned a_, unsigned b_, unsigned flags, int whole) {
        const uint32_t to = digits(a_), from = digits(b_);
        const bool over = whole < 0 || whole > 99;
        const uint32_t value = digits(unsigned(whole + 100) % 100);
        Machine& m = bench.m;
        m.r.pc = kCode;
        m.r.sr = uint16_t(0x2700 | flags);
        m.r.d[0] = 0xAAAAAA00 | from;
        m.r.d[1] = 0xBBBBBB00 | to;
        m.r.a[0] = 0x9001;
        m.r.a[1] = 0x9101;
        m.r.a[2] = 0x9100;
        m.memory.put(0x9000, from, 1);
        m.memory.put(0x9100, to, 1);
        m.run(program);
        const uint32_t got = memory ? m.memory.get(0x9100, 1) : m.r.d[1] & 0xFF;
        const unsigned expected = (over ? C | X : 0u) | (value == 0 ? flags & Z : 0u);
        const bool good = got == value && (m.r.sr & (C | X | Z)) == int(expected) && (memory || m.r.d[1] >> 8 == 0xBBBBBB);
        if (!good && ++bench.bad <= 20) std::printf("  FAIL %s of %02X and %02X, flags %02X: %02X %02X\n", name, unsigned(to), unsigned(from), flags, unsigned(got), unsigned(m.r.sr & 0xFFu));
        CHECK(good);
    };
    for (unsigned a_ = 0; a_ < 100; ++a_) {
        for (unsigned flags : {0u, unsigned(X), unsigned(Z), unsigned(X | Z)}) {
            const int x = flags & X ? 1 : 0;
            for (unsigned b_ = 0; b_ < 100; ++b_) {
                run("abcd", {0xC300}, false, a_, b_, flags, int(a_ + b_) + x);
                run("sbcd", {0x8300}, false, a_, b_, flags, int(a_) - int(b_) - x);
            }
            const unsigned b_ = a_ * 7 % 100;
            run("abcd in memory", {0xC308}, true, a_, b_, flags, int(a_ + b_) + x);
            run("sbcd in memory", {0x8308}, true, a_, b_, flags, int(a_) - int(b_) - x);
            run("nbcd", {0x4801}, false, a_, 0, flags, -int(a_) - x);
            run("nbcd in memory", {0x4812}, true, a_, 0, flags, -int(a_) - x);
        }
    }
}

// Shifts, from the bits: the number as a string of bits, moved at once.
struct Shifted { uint32_t value; unsigned flags; };
Shifted shifted(unsigned what, bool left, uint32_t value, unsigned size, unsigned count, unsigned flags) {
    const int bits = 8 * int(size), n = int(count);
    const bool x = (flags & X) != 0;
    // What stands at a place, seen from the number before: outside it zeros, copies of the sign, or for the rotations the ring (with X as one more place).
    const auto bit = [&](int place) -> bool {
        const auto inside = [&](int p) { return (value >> p & 1) != 0; };
        if (what == 3) return inside(((place % bits) + bits) % bits);
        if (what == 2) {
            const int ring = bits + 1, p = ((place % ring) + ring) % ring;
            return p == bits ? x : inside(p);
        }
        if (place >= 0 && place < bits) return inside(place);
        return place >= bits && what == 0 && !left && inside(bits - 1);
    };
    uint32_t result = 0;
    for (int p = 0; p < bits; ++p) if (bit(left ? p - n : p + n)) result |= 1u << p;
    // The last bit that went out.
    bool out = false;
    if (n) out = left ? bit(bits - n) : bit(n - 1);
    unsigned after_it = nz(result, size);
    if (n == 0) after_it |= (what == 2 && x ? C : 0u) | (flags & X);
    else after_it |= (out ? C : 0u) | (what == 3 ? flags & X : out ? X : 0u);
    if (what == 0 && left) {                                        // V: the bits that were the sign on the way were not all the same
        bool same = true;
        for (int p = bits - 1; p >= bits - 1 - n; --p) if (bit(p) != bit(bits - 1)) same = false;
        if (!same) after_it |= V;
    }
    return {result, after_it};
}

TEST_CASE(shifts) {
    Machine m;
    Chance chance;
    int bad = 0;
    const char* const names[4] = {"as", "ls", "rox", "ro"};
    for (unsigned what = 0; what < 4; ++what) for (unsigned left = 0; left < 2; ++left) for (unsigned size : {1u, 2u, 4u}) for (unsigned count = 0; count < 64 + 8; ++count) {
        for (int round = 0; round < 26; ++round) {
            const uint32_t value = round < 22 ? values()[round] : chance.next();
            const unsigned flags = round & 1 ? unsigned(X) : unsigned(Z | V | C);
            const bool by_register = count < 64;
            const unsigned places = by_register ? count : (count - 64 ? count - 64 : 8);
            const Shifted expected = shifted(what, left != 0, part(value, size), size, places, flags);
            m.r.pc = kCode;
            m.r.sr = uint16_t(0x2700 | flags);
            m.r.d[1] = value;
            m.r.d[2] = count | 0xFFFFFFC0;                          // only six bits count
            const int clocks = m.run({uint16_t(0xE000 | (by_register ? 2 : places & 7) << 9 | left << 8 | bits_of(size) | (by_register ? 0x20 : 0) | what << 3 | 1)});
            ++nue_test::checks();
            if (part(m.r.d[1], size) == expected.value && (m.r.sr & 0xFFu) == expected.flags && clocks == int((size == 4 ? 8 : 6) + 2 * places) && (size == 4 || m.r.d[1] >> 8 * size == value >> 8 * size)) continue;
            ++nue_test::failures();
            if (++bad <= 20)
                std::printf("  FAIL %s%c.%u of %08X by %u, flags %02X: %08X %02X, expected %08X %02X\n", names[what], left ? 'l' : 'r', size, unsigned(value), places, flags, unsigned(m.r.d[1]), unsigned(m.r.sr & 0xFFu),
                            unsigned(expected.value), expected.flags);
        }
    }
    // In memory: a word, by one place.
    for (unsigned what = 0; what < 4; ++what) for (unsigned left = 0; left < 2; ++left) for (int round = 0; round < 200; ++round) {
        const uint32_t value = part(round < 22 ? values()[round] : chance.next(), 2);
        const unsigned flags = chance.next() & 0x1F;
        const Shifted expected = shifted(what, left != 0, value, 2, 1, flags);
        m.r.pc = kCode;
        m.r.sr = uint16_t(0x2700 | flags);
        m.r.a[2] = 0x9100;
        m.memory.put(0x9100, value, 2);
        m.run({uint16_t(0xE0D2 | what << 9 | left << 8)});
        CHECK_EQ(m.memory.get(0x9100, 2), expected.value);
        CHECK_EQ(m.r.sr & 0xFFu, expected.flags);
    }
}

int ones(uint32_t value) { int n = 0; for (int i = 0; i < 32; ++i) n += value >> i & 1; return n; }

TEST_CASE(products) {
    Machine m;
    Chance chance;
    for (int i = 0; i < 22 * 22 + 5000; ++i) {
        const uint32_t to = i < 22 * 22 ? values()[i / 22] : chance.next(), from = i < 22 * 22 ? values()[i % 22] : chance.next();
        const uint32_t whole = uint32_t(uint64_t(to & 0xFFFF) * (from & 0xFFFF)), with = uint32_t(with_sign(to, 2) * with_sign(from, 2));
        m.r.pc = kCode;
        m.r.sr = 0x2700 | V | C | X;
        m.r.d[0] = from;
        m.r.d[1] = to;
        int clocks = m.run({0xC2C0});                               // mulu d0,d1
        CHECK_EQ(m.r.d[1], whole);
        CHECK_EQ(m.r.sr & 0xFFu, nz(whole, 4) | X);
        CHECK_EQ(clocks, 38 + 2 * ones(from & 0xFFFF));
        m.r.pc = kCode;
        m.r.d[1] = to;
        clocks = m.run({0xC3C0});                                   // muls
        CHECK_EQ(m.r.d[1], with);
        CHECK_EQ(m.r.sr & 0xFFu, nz(with, 4) | X);
        int changes = from & 1;                                     // where a bit differs from the one below it; below the lowest there is a 0
        for (int b = 1; b < 16; ++b) changes += (from >> b & 1) != (from >> (b - 1) & 1);
        CHECK_EQ(clocks, 38 + 2 * changes);
    }
}

TEST_CASE(quotients) {
    Machine m;
    Chance chance;
    int kept = 0, divided = 0;
    for (int i = 0; i < 22 * 22 + 20000; ++i) {
        uint32_t to = i < 22 * 22 ? values()[i / 22] : chance.next(), from = i < 22 * 22 ? values()[i % 22] : chance.next();
        if (i & 1 && i >= 22 * 22) to = uint32_t(with_sign(to, 4) >> (from >> 16 & 15));                                                   // so that many fit
        if ((from & 0xFFFF) == 0) continue;
        for (unsigned word : {0x82C0u, 0x83C0u}) {                  // divu d0,d1; divs
            const bool with = word == 0x83C0;
            const int64_t a_ = with ? with_sign(to, 4) : int64_t(to), b_ = with ? with_sign(from, 2) : int64_t(from & 0xFFFF);
            const int64_t quotient = a_ / b_, rest = a_ % b_;       // C++ cuts towards zero, and the rest has the dividend's sign, as here
            const bool fits = with ? fits_in(quotient, 2) : quotient <= 0xFFFF;
            m.r.pc = kCode;
            m.r.sr = 0x2700 | C | Z | X;
            m.r.d[0] = from;
            m.r.d[1] = to;
            const int clocks = m.run({uint16_t(word)});
            if (fits) {
                ++divided;
                CHECK_EQ(m.r.d[1], (uint32_t(rest) & 0xFFFF) << 16 | (uint32_t(quotient) & 0xFFFF));
                CHECK_EQ(m.r.sr & 0xFFu, nz(uint32_t(quotient), 2) | X);
            } else {
                ++kept;
                CHECK_EQ(m.r.d[1], to);
                CHECK_EQ(m.r.sr & (V | C | X), V | X);
            }
            CHECK(fits ? clocks >= (with ? 120 : 76) && clocks <= (with ? 158 : 140) : clocks >= 10 && clocks <= 158);                    // the manual's most; how many exactly is in the tables of its times
            CHECK_EQ(m.r.pc, kCode + 2);
        }
    }
    CHECK(kept > 5000 && divided > 5000);

    // The time, worked out by hand. divu: 76, and for each of the first 15 steps 4 when nothing fits and 2 when it fits only after a look.
    const auto time = [&](unsigned word, uint32_t to, uint32_t from) {
        m.r.pc = kCode;
        m.r.d[0] = from;
        m.r.d[1] = to;
        return m.run({uint16_t(word)});
    };
    CHECK_EQ(time(0x82C0, 0, 1), 76 + 15 * 4);                      // no step fits
    CHECK_EQ(time(0x82C0, 0xFFFF, 1), 76 + 15 * 2);                 // all fit, and each after a look
    CHECK_EQ(time(0x82C0, 0xAAAA, 1), 76 + 8 * 2 + 7 * 4);          // the quotient is 1010101010101010: of its upper 15 bits 8 are ones
    CHECK_EQ(time(0x82C0, 0x10000, 1), 10);                         // it does not fit: seen at once
    // divs: 120 for two positive numbers and 2 for each 0 in the upper 15 bits of the quotient; 122 for a divisor below 0, 126 for a dividend below 0, 124 for both
    CHECK_EQ(time(0x83C0, 0x7FFF, 1), 120 + 2);
    CHECK_EQ(time(0x83C0, 1, 1), 120 + 30);
    CHECK_EQ(time(0x83C0, 0x7FFF, 0xFFFF), 122 + 2);
    CHECK_EQ(time(0x83C0, 0xFFFF8001, 1), 126 + 2);
    CHECK_EQ(time(0x83C0, 0xFFFF8001, 0xFFFF), 124 + 2);
    CHECK_EQ(time(0x83C0, 0x10000, 1), 16);
    CHECK_EQ(time(0x83C0, 0xFFFF0000, 1), 18);
}

TEST_CASE(bits) {
    Machine m;
    Chance chance;
    for (int i = 0; i < 4000; ++i) {
        const uint32_t value = chance.next(), number_ = chance.next();
        const unsigned what = i & 3;
        for (bool counted : {false, true}) for (bool memory : {false, true}) {
            const unsigned places = memory ? 8 : 32, place = number_ % places;
            const uint32_t was = memory ? value & 0xFF : value;
            const uint32_t with = was / (1u << place) % 2 ? was : was + (1u << place), without = with - (1u << place);
            const uint32_t expected = what == 0 ? was : what == 1 ? with + without - was : what == 2 ? without : with;
            m.r.pc = kCode;
            m.r.sr = uint16_t(0x2700 | (value & 0x1F));
            m.r.d[0] = number_;
            m.r.d[1] = value;
            m.r.a[2] = 0x9100;
            m.memory.put(0x9100, value & 0xFF, 1);
            const Ea ea = memory ? at(2) : d(1);
            const int clocks = m.run(counted ? op(0x0800 | what << 6, ea, {uint16_t(number_)}) : op(0x0100 | what << 6, ea));
            CHECK_EQ(memory ? m.memory.get(0x9100, 1) : m.r.d[1], expected);
            CHECK_EQ(m.r.sr & 0xFFu, (value & 0x1Fu & ~unsigned(Z)) | (was == with ? 0u : Z));
            if (!memory && what) CHECK_EQ(clocks, 6 + (place > 15 ? 2 : 0) + (what == 2 ? 2 : 0) + (counted ? 4 : 0));
        }
        // tas
        m.r.pc = kCode;
        m.r.sr = uint16_t(0x2700 | (number_ & 0x1F));
        m.memory.put(0x9100, value & 0xFF, 1);
        m.run(op(0x4AC0, at(2)));
        CHECK_EQ(m.memory.get(0x9100, 1), (value & 0x7F) + 0x80);
        CHECK_EQ(m.r.sr & 0xFFu, nz(value, 1) | (number_ & X));
    }
}

TEST_CASE(registers_among_themselves) {
    Machine m;
    m.r.d[2] = 0x12348765;
    m.r.d[3] = 0xAAAA5555;
    m.r.a[4] = 0x00123456;
    m.r.a[5] = 0x00654321;
    m.r.sr = 0x2700 | X | V | C;
    const auto run = [&](Words words) { m.r.pc = kCode; m.run(words); };
    run({0x4842});                                                  // swap d2
    CHECK_EQ(m.r.d[2], 0x87651234u);
    CHECK_EQ(m.r.sr, 0x2700 | X | N);
    run({0x4842});
    CHECK_EQ(m.r.d[2], 0x12348765u);
    CHECK_EQ(m.r.sr, 0x2700 | X);
    run({0x48C2});                                                  // ext.l d2
    CHECK_EQ(m.r.d[2], 0xFFFF8765u);
    CHECK_EQ(m.r.sr, 0x2700 | X | N);
    run({0x4882});                                                  // ext.w d2: from the byte 65
    CHECK_EQ(m.r.d[2], 0xFFFF0065u);
    CHECK_EQ(m.r.sr, 0x2700 | X);
    m.r.sr = 0x2700 | Z;
    run({0xC543});                                                  // exg d2,d3
    CHECK_EQ(m.r.d[2], 0xAAAA5555u);
    CHECK_EQ(m.r.d[3], 0xFFFF0065u);
    run({0xC94D});                                                  // exg a4,a5
    CHECK_EQ(m.r.a[4], 0x00654321u);
    CHECK_EQ(m.r.a[5], 0x00123456u);
    run({0xC58C});                                                  // exg d2,a4
    CHECK_EQ(m.r.d[2], 0x00654321u);
    CHECK_EQ(m.r.a[4], 0xAAAA5555u);
    CHECK_EQ(m.r.sr, 0x2700 | Z);
}

}  // namespace

TEST_MAIN_BEGIN
    RUN(sums_and_logic);
    RUN(immediates);
    RUN(address_registers);
    RUN(decimal_numbers);
    RUN(shifts);
    RUN(products);
    RUN(quotients);
    RUN(bits);
    RUN(registers_among_themselves);
TEST_MAIN_END
