// Jump tables. Each case is one way to write a switch, with the compiler or the library that makes it; the sequences are typed from cpu_sh.md 3.5 and from what the analysis files say in their heads, the entries are
// computed here. A case says where the jump is, where the table is, how many bytes of the program it covers and where it leads.
#include "analyse_support.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;

struct Expect {
    uint32_t jump = 0, table = 0, bytes = 0, view = 0;
    std::vector<uint32_t> targets;
};
using Write = void (*)(Assembler&, Expect&);

static uint32_t jump(Assembler& a, Expect& e) { return e.jump = a.here(); }
// `count` functions' worth of `rts ; mov #k,r0`, 4 bytes each, from here.
static void cases(Assembler& a, Expect& e, unsigned count) {
    for (unsigned k = 0; k < count; ++k) { e.targets.push_back(a.here()); a.rts(); a.mov(int(k + 1), r0); }
}
static void table(Assembler& a, Expect& e, uint32_t bytes) { a.align(4); e.table = a.here(); e.bytes = bytes; }

static void check(const char* name, Write write) {
    for (Profile p : kBoth) {
        Assembler a(base_of(p), p);
        a.function("main");
        Expect e;
        write(a, e);
        const Looked l = look(a.program(name));
        std::printf("  %s, %s\n", name, profile_name(p));
        CHECK_CLEAN(l);
        CHECK_EQ(functions(l).size(), size_t(1));
        const JumpTable* t = l.table(e.jump);
        CHECK(t != nullptr);
        if (!t) { l.print(); continue; }
        CHECK_EQ(t->table, e.table);
        CHECK_EQ(t->view, e.view);
        CHECK(!t->open && t->outside.empty());
        CHECK_LIST(t->targets, e.targets);
        CHECK_EQ(l.analysis.coverage[0].tables, e.bytes);
        const GuestFunction& main = l.need(base_of(p));
        for (uint32_t to : e.targets) CHECK_EQ(main.labels.count(to), size_t(1));
        CHECK_EQ(main.targets.count(e.jump), size_t(0));
    }
}

// ---------------------------------------------------------------------------------------------------- Hitachi's compiler and its library
// switch, entries of 16 bits: the distance from the braf + 4
static void hitachi_words(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.mov(4, r1); a.cmp_hs(r1, r4); a.bt(other);
    a.mov(r4, r0); a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
    const uint32_t j = jump(a, e); a.braf(r0); a.nop();
    table(a, e, 8); a.bind(t);
    for (uint32_t k = 0; k < 4; ++k) a.half(uint16_t(e.table + 8 + 4 * k - (j + 4)));
    cases(a, e, 4);
    a.bind(other); a.rts(); a.nop();
}
// the same with cases before the switch: a distance has a sign
static void hitachi_words_back(Assembler& a, Expect& e) {
    const auto start = a.label(), other = a.label(), t = a.label();
    a.bra(start); a.nop();
    const uint32_t back = a.here();
    a.rts(); a.mov(9, r0);
    a.bind(start);
    a.mov(2, r1); a.cmp_hs(r1, r4); a.bt(other);
    a.mov(r4, r0); a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
    const uint32_t j = jump(a, e); a.braf(r0); a.nop();
    table(a, e, 4); a.bind(t);
    a.half(uint16_t(back - (j + 4))); a.half(uint16_t(e.table + 4 - (j + 4)));
    e.targets.push_back(back);
    cases(a, e, 1);
    a.bind(other); a.rts(); a.nop();
}
// entries of 32 bits, for long functions
static void hitachi_longs(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.mov(3, r1); a.cmp_hs(r1, r4); a.bt(other);
    a.mov(r4, r0); a.shll2(r0); a.mov(r0, r1); a.mova(t); a.load_r0(32, r1, r0);
    const uint32_t j = jump(a, e); a.braf(r0); a.nop();
    table(a, e, 12); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.word(e.table + 12 + 4 * k - (j + 4));
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
}
// the comparison first, and a jump over the default: `cmp/hi ; bf/s near ; slot ; bra default ; nop ; near:`
static void hitachi_far_default(Assembler& a, Expect& e) {
    const auto near_ = a.label(), other = a.label(), t = a.label();
    a.mov(2, r1); a.cmp_hi(r1, r4); a.bf_s(near_); a.mov(r4, r0);
    a.bra(other); a.nop();
    a.bind(near_);
    a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
    const uint32_t j = jump(a, e); a.braf(r0); a.nop();
    table(a, e, 6); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(e.table + 6 + 4 * k - (j + 4)));
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
}
// the library: addresses, an index that counts bytes and may be the bound itself
static void library(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.mov(8, r1); a.cmp_hs(r0, r1); a.bf(other);
    a.literal(t, r2); a.load_r0(32, r2, r3);
    jump(a, e); a.jmp(r3); a.nop();
    a.bind(other); a.rts(); a.nop();
    a.pool();
    table(a, e, 12); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.word(e.table + 12 + 4 * k + e.view);
    cases(a, e, 3);
}
static void library_addresses(Assembler& a, Expect& e) { library(a, e); }
// a program that was linked for another view of its memory than the one it was loaded through
static void library_other_view(Assembler& a, Expect& e) {
    e.view = a.begin() == base_of(Profile::sh4) ? 0x80000000u : kUncached;                // 0x0C010000 for 0x8C010000
    library(a, e);
}
// the shift ladders of the library: signed bytes added to an address in the middle of the ladder
static void library_ladder(Assembler& a, Expect& e) {
    const auto other = a.label(), bytes = a.label(), middle = a.label();
    a.mov(3, r1); a.cmp_ge(r1, r4); a.bt(other);
    a.literal(bytes, r2); a.add(r4, r2); a.load(8, r2, r2); a.literal(middle, r3); a.add(r2, r3);
    jump(a, e); a.jmp(r3); a.nop();
    const uint32_t first = a.here();
    a.shll(r5);
    a.bind(middle);
    a.shll(r5);
    a.bind(other); a.rts(); a.mov(r5, r0);
    a.pool();
    e.table = a.here();
    e.bytes = 4;
    a.bind(bytes);
    a.byte(uint8_t(-2)); a.byte(2); a.byte(0); a.byte(0xFF);     // the last one is padding: three are used
    e.targets = {first, first + 4, first + 2};
}
// the same with an index that begins at 1
static void library_ladder_offset(Assembler& a, Expect& e) {
    const auto other = a.label(), bytes = a.label(), middle = a.label();
    a.mov(3, r1); a.cmp_ge(r1, r4); a.bt(other);
    a.literal(bytes, r2); a.add(1, r4); a.add(r2, r4); a.load(8, r4, r2); a.literal(middle, r3); a.add(r2, r3);
    jump(a, e); a.jmp(r3); a.nop();
    const uint32_t first = a.here();
    a.shll(r5);
    a.bind(middle);
    a.shll(r5);
    a.bind(other); a.rts(); a.mov(r5, r0);
    a.pool();
    e.table = a.here() + 1;
    e.bytes = 4;                                                 // two halfwords: one byte of each belongs to it at least
    a.bind(bytes);
    a.byte(0xFF); a.byte(uint8_t(-2)); a.byte(2); a.byte(0);
    e.targets = {first, first + 4, first + 2};
}

// ---------------------------------------------------------------------------------------------------- GCC
// casesi, bytes without a sign: the distance from the braf + 4, with a case more than 127 bytes away
static void gcc_bytes(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.load(8, r5, r1); a.op(Op::extu_b, r1, r1);                 // the index is a byte of memory
    a.mov(3, r2); a.cmp_hi(r2, r1); a.bt(other);
    a.mova(t); a.load_r0(8, r1, r1); a.op(Op::extu_b, r1, r1);
    const uint32_t j = jump(a, e); a.braf(r1); a.nop();
    table(a, e, 4); a.bind(t);
    const uint32_t first = e.table + 4, last = first + 12 + 4 + 0x80;
    for (uint32_t to : {first, first + 4, first + 8, last}) a.byte(uint8_t(to - (j + 4)));
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
    for (unsigned k = 0; k < 0x40; ++k) a.half(0xFFFF);
    cases(a, e, 1);
    CHECK_EQ(e.targets[3], last);
    CHECK(last - (j + 4) > 127);
}
// halfwords counted from the table itself: `add ; jmp @r0`
static void gcc_from_the_table(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.mov(2, r1); a.cmp_hi(r1, r4); a.bt(other);
    a.mov(r4, r1); a.add(r1, r1); a.mova(t); a.load_r0(16, r1, r1); a.add(r1, r0);
    jump(a, e); a.jmp(r0); a.nop();
    table(a, e, 6); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(6 + 4 * k));
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
}
// the same and nobody compares: it ends where its first case begins
static void gcc_without_a_bound(Assembler& a, Expect& e) {
    const auto t = a.label();
    a.mov(r4, r1); a.add(r1, r1); a.mova(t); a.load_r0(16, r1, r1); a.add(r1, r0);
    jump(a, e); a.jmp(r0); a.nop();
    table(a, e, 6); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(6 + 4 * k));
    cases(a, e, 3);
}
// addresses, and a first case that is not 0
static void gcc_addresses(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.mov(r4, r1); a.add(-5, r1); a.mov(2, r2); a.cmp_hi(r2, r1); a.bt(other);
    a.shll2(r1); a.mova(t); a.load_r0(32, r1, r1);
    jump(a, e); a.jmp(r1); a.nop();
    table(a, e, 12); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.word(e.table + 12 + 4 * k);
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
}
// computed here, and the jump stands behind the pool that the function needed on the way
static void gcc_jump_behind_a_pool(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label(), go = a.label();
    a.literal(0x12345678, r7);
    a.mov(2, r1); a.cmp_hi(r1, r4); a.bt(other);
    a.mov(r4, r1); a.add(r1, r1); a.mova(t); a.load_r0(16, r1, r1); a.bra(go); a.add(r1, r0);
    a.pool();
    table(a, e, 6); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(6 + 4 + 4 * k));
    a.bind(go);
    jump(a, e); a.jmp(r0); a.nop();
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
}
// the bound was put on the stack and comes back, as the index does: too few registers
static void bound_on_the_stack(Assembler& a, Expect& e) {
    const auto other = a.label(), t = a.label();
    a.add(-8, r15); a.mov(3, r1); a.store_disp(r1, 4, r15); a.store(32, r4, r15);
    a.mov(0, r1); a.mov(0, r4);
    a.load_disp(4, r15, r2); a.load(32, r15, r3); a.cmp_hs(r2, r3); a.bt_s(other); a.add(8, r15);
    a.mov(r3, r0); a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
    const uint32_t j = jump(a, e); a.braf(r0); a.nop();
    table(a, e, 6); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(e.table + 6 + 4 * k - (j + 4)));
    cases(a, e, 3);
    a.bind(other); a.rts(); a.nop();
}
// `and` instead of a comparison, and more cases than the table has: it does not run into its own targets
static void bound_by_a_mask(Assembler& a, Expect& e) {
    const auto t = a.label();
    a.mov(r4, r0); a.op(Op::and_imm, 0, 0, 7); a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
    const uint32_t j = jump(a, e); a.braf(r0); a.nop();
    table(a, e, 6); a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(e.table + 6 + 4 * k - (j + 4)));
    cases(a, e, 3);
}

// ---------------------------------------------------------------------------------------------------- assembly language
// a 68000 program's `jmp table(pc,d0.w)`: words counted from the table, the handlers behind it
static void words_then_handlers(Assembler& a, Expect& e) {
    const auto t = a.label();
    a.literal(t, r1); a.load_r0(16, r1, r2); a.add(r1, r2);
    jump(a, e); a.jmp(r2); a.nop();
    a.pool();
    e.table = a.here();
    e.bytes = 6;
    a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(6 + 4 * k));
    cases(a, e, 3);
}
// the same read from two bytes before it, for a counter that begins at 2
static void words_from_two(Assembler& a, Expect& e) {
    const auto t = a.label();
    a.literal(t, r1); a.mov(r1, r3); a.add(-2, r3); a.load_r0(16, r3, r2); a.add(r1, r2);
    jump(a, e); a.jmp(r2); a.nop();
    a.pool();
    e.table = a.here();
    e.bytes = 6;
    a.bind(t);
    for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(6 + 4 * k));
    cases(a, e, 3);
}
// a copy of blocks entered on the way: addresses near the jump, as long as they are some
static void block_copy(Assembler& a, Expect& e) {
    const auto t = a.label();
    a.literal(t, r1); a.load_r0(32, r1, r2); a.add(-4, r0);
    jump(a, e); a.jmp(r2); a.nop();
    a.pool();
    e.table = a.here();
    e.bytes = 12;
    a.bind(t);
    const uint32_t first = e.table + 12 + 4;
    for (uint32_t k = 0; k < 3; ++k) a.word(first + 4 * k);
    a.word(0);
    for (uint32_t k = 0; k < 3; ++k) { e.targets.push_back(a.here()); a.load_inc(32, r4, r3); a.store_dec(32, r3, r5); }
    a.rts(); a.nop();
}
// records: an address and a number each, the mask says how many
static void records(Assembler& a, Expect& e) {
    const auto t = a.label();
    a.mov(r4, r0); a.op(Op::and_imm, 0, 0, 3); a.shll2(r0); a.shll(r0); a.mov(r0, r1); a.mova(t); a.add(r1, r0);
    a.load_inc(32, r0, r3); a.load(32, r0, r4);
    jump(a, e); a.jmp(r3); a.nop();
    table(a, e, 32); a.bind(t);
    for (uint32_t k = 0; k < 4; ++k) { a.word(e.table + 32 + 4 * k); a.word(1000 + k); }
    cases(a, e, 4);
}
// no table: `braf` into a run of `bra`
static void run_of_branches(Assembler& a, Expect& e) {
    const auto x = a.label(), y = a.label();
    a.mov(r4, r0); a.op(Op::and_imm, 0, 0, 3); a.shll2(r0);
    jump(a, e); a.braf(r0); a.nop();
    for (unsigned k = 0; k < 4; ++k) { e.targets.push_back(a.here()); a.bra(k & 1 ? y : x); a.nop(); }
    a.bind(x); a.rts(); a.mov(1, r0);
    a.bind(y); a.rts(); a.mov(2, r0);
}
// the same behind a `mova`, with an index that nobody checks
static void run_of_branches_without_a_bound(Assembler& a, Expect& e) {
    const auto t = a.label(), x = a.label();
    a.mova(t); a.add(r4, r0);
    jump(a, e); a.jmp(r0); a.nop();
    a.align(4);
    a.bind(t);
    for (unsigned k = 0; k < 3; ++k) { e.targets.push_back(a.here()); a.bra(x); a.nop(); }
    a.mov(1, r1);                                                // nobody comes here
    a.bind(x); a.rts(); a.mov(1, r0);
}
// two ways through the function, each with its own address
static void one_of_two(Assembler& a, Expect& e) {
    const auto x = a.label(), y = a.label(), go = a.label();
    a.tst(r4, r4); a.literal(x, r1); a.bt(go); a.literal(y, r1);
    a.bind(go);
    jump(a, e); a.jmp(r1); a.nop();
    a.pool();
    a.bind(x); cases(a, e, 1);
    a.bind(y); cases(a, e, 1);
}

TEST_CASE(hitachi) {
    check("hitachi_words", hitachi_words);
    check("hitachi_words_back", hitachi_words_back);
    check("hitachi_longs", hitachi_longs);
    check("hitachi_far_default", hitachi_far_default);
    check("library_addresses", library_addresses);
    check("library_other_view", library_other_view);
    check("library_ladder", library_ladder);
    check("library_ladder_offset", library_ladder_offset);
}
TEST_CASE(gcc) {
    check("gcc_bytes", gcc_bytes);
    check("gcc_from_the_table", gcc_from_the_table);
    check("gcc_without_a_bound", gcc_without_a_bound);
    check("gcc_addresses", gcc_addresses);
    check("gcc_jump_behind_a_pool", gcc_jump_behind_a_pool);
    check("bound_on_the_stack", bound_on_the_stack);
    check("bound_by_a_mask", bound_by_a_mask);
}
TEST_CASE(assembly) {
    check("words_then_handlers", words_then_handlers);
    check("words_from_two", words_from_two);
    check("block_copy", block_copy);
    check("records", records);
    check("run_of_branches", run_of_branches);
    check("run_of_branches_without_a_bound", run_of_branches_without_a_bound);
    check("one_of_two", one_of_two);
}

TEST_CASE(two_switches_and_one_jump) {
    for (Profile p : kBoth) {
        // GCC joins the ends of its switches: both compute an address and go to the same `jmp`.
        Assembler a(base_of(p), p);
        a.function("main");
        const auto second = a.label(), other = a.label(), t1 = a.label(), t2 = a.label(), go = a.label();
        const auto compute = [&](Assembler::Label t) {
            a.mov(1, r1); a.cmp_hi(r1, r4); a.bt(other);
            a.mov(r4, r1); a.add(r1, r1); a.mova(t); a.load_r0(16, r1, r1); a.bra(go); a.add(r1, r0);
        };
        a.tst(r5, r5); a.bt(second);
        compute(t1);
        a.bind(second);
        compute(t2);
        a.align(4);
        const uint32_t t = a.here(), first = t + 12;
        a.bind(t1); a.half(uint16_t(first - t)); a.half(uint16_t(first + 4 - t));
        a.bind(t2); a.half(uint16_t(first + 8 - (t + 4))); a.half(uint16_t(first + 12 - (t + 4)));
        a.bind(go);
        const uint32_t j = a.here();
        a.jmp(r0); a.nop();
        for (int k = 0; k < 4; ++k) { a.rts(); a.mov(k, r0); }
        a.bind(other); a.rts(); a.nop();
        const Looked l = look(a.program("joined"));
        CHECK_CLEAN(l);
        const JumpTable* found = l.table(j);
        CHECK(found != nullptr);
        if (!found) { l.print(); continue; }
        std::vector<uint32_t> targets = found->targets;
        std::sort(targets.begin(), targets.end());
        CHECK_LIST(targets, from(first, {0, 4, 8, 12}));
        CHECK(!found->open && found->table == 0);
        CHECK_EQ(l.analysis.coverage[0].tables, 8u);
        CHECK(std::any_of(l.analysis.used[0].begin(), l.analysis.used[0].end(), [&](const ProgramRange& r) { return r.address <= t && t + 8 <= r.address + r.size; }));
    }
}

TEST_CASE(jumps_that_stay_open) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        {
            // An unrolled loop, entered by a distance that comes from outside: every instruction can be the first.
            Assembler a(b, p);
            a.function("main");
            a.braf(r4); a.nop();                                 // 00
            for (int k = 0; k < 4; ++k) a.add(1, r0);            // 04
            a.rts(); a.nop();                                    // 0C
            const Looked l = look(a.program("open"));
            CHECK_CLEAN(l);
            const JumpTable* t = l.table(b);
            CHECK(t && t->open && t->table == 0);
            if (t) CHECK_LIST(t->targets, from(b, {0x00, 0x04, 0x06, 0x08, 0x0A, 0x0C}));
            CHECK_LIST(labels(l.need(b)), from(b, {0x00, 0x04, 0x06, 0x08, 0x0A, 0x0C}));
        }
        {
            Assembler a(b, p);
            a.function("main");
            const auto into = a.label();
            a.mova(into); a.add(r4, r0); a.jmp(r0); a.nop();     // 00
            a.bind(into);
            for (int k = 0; k < 3; ++k) a.add(1, r1);            // 08
            a.rts(); a.nop();                                    // 0E
            const Looked l = look(a.program("into"));
            CHECK_CLEAN(l);
            const JumpTable* t = l.table(b + 4);
            CHECK(t && t->open);
            if (t) CHECK_LIST(t->targets, from(b, {0x00, 0x02, 0x04, 0x08, 0x0A, 0x0C, 0x0E}));
        }
        {
            // From memory, and nothing says from which: the function has a label everywhere, and nothing is made up.
            Assembler a(b, p);
            a.function("main");
            a.load(32, r4, r0); a.braf(r0); a.nop();
            a.half(0xFFFF);
            const Looked l = look(a.program("memory"));
            CHECK_CLEAN(l);
            CHECK_LIST(labels(l.need(b)), from(b, {0x00, 0x02}));
            CHECK_LIST(blocks(l.need(b)), from(b, {0x00, 0x06}));
        }
        {
            // A table with an entry that leads nowhere is none, whatever the comparison says.
            Assembler a(b, p);
            a.function("main");
            const auto start = a.label(), other = a.label(), t = a.label();
            a.bra(start); a.nop();
            a.rts(); a.mov(1, r0);                               // 04
            a.bind(start);
            a.mov(3, r1); a.cmp_hs(r1, r4); a.bt(other);
            a.mov(r4, r0); a.shll(r0); a.mov(r0, r1); a.mova(t); a.load_r0(16, r1, r0);
            const uint32_t j = a.here();
            a.braf(r0); a.nop();
            a.bind(other); a.rts(); a.nop();
            a.align(4);
            a.bind(t);
            a.half(uint16_t(b + 4 - (j + 4))); a.half(0x7000); a.half(uint16_t(b + 4 - (j + 4)));
            const Looked l = look(a.program("wrong"));
            CHECK_CLEAN(l);
            const JumpTable* found = l.table(j);
            CHECK(found && found->open);
            CHECK_EQ(l.analysis.coverage[0].tables, 0u);
        }
    }
}

TEST_CASE(what_the_configuration_says) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        {
            Assembler a(b, p);
            a.function("main");
            a.jmp(r4); a.nop();
            a.rts(); a.mov(1, r0);                               // 04
            a.rts(); a.mov(2, r0);                               // 08
            SectionConfig s;
            s.jump_tables[b] = {b + 8, b + 4, b + 8};
            const Looked l = look(a.program("told"), about("told", s));
            CHECK_CLEAN(l);
            const JumpTable* t = l.table(b);
            CHECK(t && t->table == 0 && !t->open);
            if (t) CHECK_LIST(t->targets, from(b, {0x08, 0x04}));
            CHECK_LIST(labels(l.need(b)), from(b, {0x04, 0x08}));
        }
        {
            // It wins over what the code says.
            Assembler a(b, p);
            a.function("main");
            Expect e;
            hitachi_words(a, e);
            SectionConfig s;
            s.jump_tables[e.jump] = {e.targets[0], e.targets[2]};
            const Program program = a.program("wins");
            const Looked l = look(program, about("wins", s));
            CHECK_CLEAN(l);
            const JumpTable* t = l.table(e.jump);
            CHECK(t && t->table == 0);
            if (t) CHECK_LIST(t->targets, (std::vector<uint32_t>{e.targets[0], e.targets[2]}));
            // Where it says the same, the table is known as well.
            s.jump_tables[e.jump] = {e.targets[3], e.targets[2], e.targets[1], e.targets[0]};
            const Looked again = look(program, about("wins", s));
            t = again.table(e.jump);
            CHECK(t && t->table == e.table);
            if (t) CHECK_LIST(t->targets, (std::vector<uint32_t>{e.targets[3], e.targets[2], e.targets[1], e.targets[0]}));
            CHECK_EQ(again.analysis.coverage[0].tables, 8u);
        }
        {
            // How long a function is helps where its jump is not understood: what lies inside is looked at.
            Assembler a(b, p);
            a.jmp(r4); a.nop();
            a.rts(); a.mov(1, r0);                               // 04
            a.rts(); a.mov(2, r0);                               // 08
            a.rts(); a.mov(3, r0);                               // 0C: not its own any more
            Program program = a.program("size");
            program.functions.push_back({"main", 0, b, 0x0C});
            const Looked l = look(program);
            CHECK_CLEAN(l);
            CHECK_LIST(blocks(l.need(b)), from(b, {0x00, 0x04, 0x04, 0x08, 0x08, 0x0C}));
            CHECK_LIST(labels(l.need(b)), from(b, {0x04, 0x08}));
        }
    }
}

TEST_CASE(calls_that_choose) {
    for (Profile p : kBoth) {
        const uint32_t b = base_of(p);
        {
            Assembler a(b, p);
            a.function("main");
            const auto f = a.label(), g = a.label(), go = a.label();
            a.tst(r4, r4); a.literal(f, r1); a.bt(go); a.literal(g, r1);
            a.bind(go); a.jsr(r1); a.nop(); a.rts(); a.nop();
            a.pool();
            a.bind(f); a.rts(); a.mov(1, r0);
            a.bind(g); a.rts(); a.mov(2, r0);
            const Looked l = look(a.program("either"));
            CHECK_CLEAN(l);
            CHECK_LIST(functions(l), (std::vector<uint32_t>{b, a.address_of(f), a.address_of(g)}));
            CHECK(l.need(b).targets.empty() && l.need(b).tables.empty());
        }
        {
            // `jsr` through words: the handlers are functions, and the table is data.
            Assembler a(b, p);
            a.function("main");
            const auto t = a.label();
            a.literal(t, r1); a.load_r0(16, r1, r2); a.add(r1, r2); a.jsr(r2); a.nop(); a.rts(); a.nop();
            a.pool();
            a.bind(t);
            const uint32_t first = a.here() + 6;
            for (uint32_t k = 0; k < 3; ++k) a.half(uint16_t(6 + 4 * k));
            for (int k = 0; k < 3; ++k) { a.rts(); a.mov(k, r0); }
            const Looked l = look(a.program("handlers"));
            CHECK_CLEAN(l);
            CHECK_LIST(functions(l), (std::vector<uint32_t>{b, first, first + 4, first + 8}));
            CHECK(l.need(b).tables.empty());
            CHECK_EQ(l.analysis.coverage[0].tables, 6u);
        }
    }
}

TEST_MAIN_BEGIN
    RUN(hitachi);
    RUN(gcc);
    RUN(assembly);
    RUN(two_switches_and_one_jump);
    RUN(jumps_that_stay_open);
    RUN(what_the_configuration_says);
    RUN(calls_that_choose);
TEST_MAIN_END
