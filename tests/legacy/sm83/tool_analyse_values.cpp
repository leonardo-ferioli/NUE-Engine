// What the analysis knows of registers after an instruction: with numbers in all of them it is what the interpreter gives (whose own reference are the vectors of the family's README); with addresses and an index in
// them, the sums that programs make.
#include "analyse/constants.hpp"
#include "analyse/routine.hpp"
#include "cartridge.hpp"
#include "nue_test.h"

#include <algorithm>

using namespace nue::legacy::sm83;
using namespace nue::legacy::sm83::recomp;
using namespace nue::legacy::sm83::test;
namespace analysis = nue::legacy::sm83::recomp;

struct Numbers {
    uint32_t state = 7;
    unsigned operator()(unsigned below) { state = state * 1664525u + 1013904223u; return unsigned((uint64_t(state >> 8) * below) >> 24); }
};

static uint8_t& in(Context& c, unsigned n) {
    uint8_t* const r[] = {&c.b, &c.c, &c.d, &c.e, &c.h, &c.l, &c.f, &c.a};
    return *r[n];
}

// Every instruction that is no jump, 60 times each, from states by chance. Whatever the analysis claims to know has to be so, and it has to know nearly everything: the only unknowns are what comes out of memory that
// nobody wrote, out of flags other than the carry, and out of SP.
TEST_CASE(numbers_as_the_interpreter) {
    std::vector<uint8_t> rom(0x8000);
    Numbers random;
    for (size_t n = 0x200; n < rom.size(); ++n) rom[n] = uint8_t(random(256));
    unsigned known = 0, all = 0, bad = 0;
    for (unsigned op = 0; op < 0x200; ++op) {
        const isa::Row row = isa::row(op);
        if (!(row.flags & isa::kExists) || (row.flags & (isa::kJump | isa::kCall | isa::kReturn | isa::kStops))) continue;
        unsigned here = 0;
        for (unsigned attempt = 0; attempt < 60; ++attempt) {
            const uint8_t bytes[3] = {uint8_t(op & 0x100 ? 0xCB : op), uint8_t(op & 0x100 ? op : random(256)), uint8_t(random(256))};
            std::copy(bytes, bytes + 3, rom.begin() + 0x150);
            const RomView view(rom);
            Cartridge m(rom);
            State x;
            m.c.pc = 0x150;
            m.c.sp = 0xDFF0;
            for (unsigned n = 0; n < 8; ++n) {
                if (n == 6) continue;
                in(m.c, n) = uint8_t(random(256));
                x.r[n] = number(in(m.c, n));
            }
            m.c.f = uint8_t(random(16) << 4);
            x.carry = m.c.f & kC ? 1 : 0;
            const uint8_t high = uint8_t(random(256)), low = uint8_t(random(256) & 0xF0);              // for POP
            write(m.c, 0xDFF1, high);
            write(m.c, 0xDFF0, low);
            x.push({number(high), number(low), false});

            const Sight s{view, {0, 1}, fresh_at(at(0, 0x150))};
            Write out;
            analysis::step(s, x, isa::decode(0x150, bytes), &out);
            m.c.deadline = UINT64_MAX;
            nue::legacy::sm83::step(m.c);
            bool good = true;
            for (unsigned n = 0; n < 8; ++n) {
                if (n == 6) continue;
                ++all;
                if (!x.r[n].number()) continue;
                ++known;
                ++here;
                good = good && x.r[n].n() == in(m.c, n);
            }
            if (x.carry >= 0) good = good && (x.carry != 0) == ((m.c.f & kC) != 0);
            if (out.there && out.known && out.address >= 0xC000 && out.address < 0xDF00 && out.value.number()) good = good && m.byte(out.address) == out.value.n();
            if (!x.lost && !x.odd && (op & 0x1CF) == 0xC5) good = good && x.stack.back().high.n() == m.byte(uint16_t(m.c.sp + 1));           // PUSH
            if (!good && ++bad < 20) std::printf("  %s is not what the interpreter does\n", isa::text(op).c_str());
        }
        if (here < 5 * 60u) std::printf("  %s: %u of 420 registers known\n", isa::text(op).c_str(), here);
        CHECK(here >= 5 * 60u);
    }
    CHECK_EQ(bad, 0u);
    CHECK(known > all / 100 * 97);
}

static Expression address(uint16_t n) { Expression e; e.offset = n; return e; }

TEST_CASE(halves_and_words) {
    CHECK(word(number(0x12), number(0x34)) == address(0x1234));
    CHECK(half(address(0x1234), true) == number(0x12) && half(address(0x1234), false) == number(0x34));
    // The table at 4A21 plus three times an index, taken apart and put together.
    Expression e = address(0x4A21);
    e.scale = 3;
    e.index = mixed(1, 2);
    CHECK(word(half(e, true), half(e, false)) == e);
    // With the upper half as a number: the carry was added on another way.
    CHECK(word(number(0x4A), half(e, false)) == e);
    // A page and an offset that nobody knows.
    const Expression page = word(number(0x40), some(mixed(3, 4)));
    CHECK(page.offset == 0x4000 && page.scale == 1 && page.index == mixed(3, 4));
    // Two unknown halves are one unknown word, always the same.
    CHECK(word(some(mixed(1, 1)), some(mixed(1, 2))) == word(some(mixed(1, 1)), some(mixed(1, 2))));
    CHECK(!(word(some(mixed(1, 1)), some(mixed(1, 2))) == word(some(mixed(1, 2)), some(mixed(1, 1)))));
    // Sums: twice and once is three times; two different ones are a new one; doubling an index that was moved first is another index.
    Expression a = address(0);
    a.scale = 1;
    a.index = 77;
    CHECK(sum(doubled(a), a).scale == 3 && sum(doubled(a), a).index == 77);
    CHECK(sum(sum(a, address(0x4000)), address(0x0010)).offset == 0x4010);
    CHECK(doubled(sum(a, address(0xFF))).offset == 0 && doubled(sum(a, address(0xFF))).index != 77);
    CHECK(doubled(sum(a, address(0x2000))).offset == 0x4000 && doubled(sum(a, address(0x2000))).scale == 2);
    // The registers that a routine is given have names from 1 on.
    Expression hl;
    hl.base = Base::hl;
    CHECK(index_of(half(hl, true)) == reg::h + 1 && index_of(half(hl, false)) == reg::l + 1 && index_of(some(8)) == 8);
}

TEST_CASE(meeting) {
    std::vector<uint8_t> rom(0x4000 * 16);
    rom[0x147] = 0x19;
    const RomView view(rom);
    State a, b;
    for (State* x : {&a, &b}) {
        for (Value& v : x->r) v = number(1);
        x->mapper = {number(3), number(0), number(0)};
        x->store(0xC000, number(9));
        x->store(0xC001, number(9));
        x->push({number(1), number(2), true});
        x->ime = 1;
    }
    State same = a;
    join(same, b, joined_at(at(0, 0x200)), view);
    CHECK(same == a && hash(same) == hash(a));

    b.r[reg::b] = number(2);
    b.mapper[0] = number(5);
    b.store(0xC001, number(8));
    b.push({number(3), number(4), false});
    b.ime = 0;
    join(a, b, joined_at(at(0, 0x200)), view);
    CHECK(a.r[reg::b] == some(joined_at(at(0, 0x200)) | reg::b) && a.r[reg::c] == number(1));
    CHECK(a.cell(0xC000) && *a.cell(0xC000) == number(9) && !a.cell(0xC001));
    CHECK(shown_bank(view, a, 1) == -1 && shown_banks(view, a) == (std::vector<uint16_t>{3, 5}));
    CHECK(a.ime == -1 && a.lost && a.stack.size() == 1 && !a.stack[0].called);         // the tops are what can be compared
    // Again with the same: nothing changes any more, or a loop would be followed for ever.
    const State once = a;
    join(a, b, joined_at(at(0, 0x200)), view);
    CHECK(a == once);

    // B turns out to be 7, and so is everything that was copied from it.
    a.r[reg::e] = a.r[reg::b];
    a.mapper[0] = a.r[reg::b];
    refine(a, a.r[reg::b], 7);
    CHECK(a.r[reg::b] == number(7) && a.r[reg::e] == number(7) && shown_bank(view, a, 1) == 7);

    // Nine banks are too many to look at each.
    State many = same;
    for (unsigned bank = 4; bank < 12; ++bank) {
        State other = same;
        other.mapper[0] = number(bank);
        join(many, other, joined_at(at(0, 0x300)), view);
        CHECK_EQ(shown_banks(view, many).size(), bank < 11 ? size_t(bank - 2) : size_t(0));
    }
}

// What a routine leaves, in unknowns, and in the numbers of one that calls it.
TEST_CASE(summary) {
    std::vector<uint8_t> rom(0x10000);
    const uint8_t code[] = {
        0xE1,                                                      // 0200 POP HL
        0x2A, 0x47,                                                // LD A,(HL+); LD B,A
        0x23,                                                      // INC HL
        0xE5,                                                      // PUSH HL
        0x7B, 0xEA, 0x00, 0x20,                                    // LD A,E; LD (2000),A
        0xEA, 0x00, 0xC0,                                          // LD (C000),A
        0x0C, 0xC9,                                                // INC C; RET
    };
    std::copy(std::begin(code), std::end(code), rom.begin() + 0x200);
    rom[0x303] = 0x5A;
    const RomView view(rom);
    Config config;
    Routines routines(config, view);
    const Summary& s = routines.of(at(0, 0x200));
    CHECK(s.known && s.returns && s.arguments == 2 && s.transfers.empty());
    CHECK(s.exits.size() == 1 && s.exits.begin()->jump == at(0, 0x020D) && s.exits.begin()->site == at(0, 0x020D));
    CHECK(&s == &routines.of(at(0, 0x200)));

    State x;
    for (unsigned n = 0; n < 8; ++n) x.r[n] = number(0x10 + n);
    x.store(0xC005, number(1));
    const Sight sight{view, {0, 1}, fresh_at(at(0, 0x300))};
    const Caller caller(sight, x, at(0, 0x300), 0x303);
    const State after = caller.outcome(s.after, true);
    CHECK(after.r[reg::b] == number(0x5A) && after.r[reg::c] == number(0x12) && after.r[reg::d] == number(0x12) && after.r[reg::e] == number(0x13));
    CHECK(after.r[reg::h] == number(0x03) && after.r[reg::l] == number(0x05) && after.r[reg::a] == number(0x13));
    CHECK(after.cell(0xC000) && *after.cell(0xC000) == number(0x13) && after.cell(0xC005) && *after.cell(0xC005) == number(1));
    CHECK_EQ(shown_bank(view, after, 1), 0x13 % 4);

    // One half of a pair is known, and the other is not: what is done to it alone is known as well.
    const uint8_t halves[] = {0x04, 0x1C, 0x24, 0xC9};             // 0400 INC B; INC E; INC H; RET
    std::copy(std::begin(halves), std::end(halves), rom.begin() + 0x400);
    x.r[reg::c] = some(mixed(5, 5));
    x.r[reg::d] = some(mixed(6, 6));
    x.r[reg::h] = some(mixed(7, 7));
    const State then = caller.outcome(routines.of(at(0, 0x400)).after, true);
    CHECK(then.r[reg::b] == number(0x11) && then.r[reg::c] == x.r[reg::c] && then.r[reg::d] == x.r[reg::d] && then.r[reg::e] == number(0x14));
    CHECK(!then.r[reg::h].number() && then.r[reg::l] == number(0x15));
}

TEST_MAIN_BEGIN
RUN(numbers_as_the_interpreter);
RUN(halves_and_words);
RUN(meeting);
RUN(summary);
TEST_MAIN_END
