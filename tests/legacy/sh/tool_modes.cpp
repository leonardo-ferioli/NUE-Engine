// Which form of a floating point instruction runs where (analyse/modes.hpp), on small programs, by the address of the instruction. What is expected is worked out by hand from the instructions. PR and SZ are written as two
// characters: 0, 1, or ? where nothing is known.
#include "analyse/modes.hpp"
#include "analyse_support.hpp"

using namespace nue::legacy::sh;
using namespace nue::legacy::sh::test;
using recomp::FpuModes;
using recomp::Mode;

namespace {

constexpr uint32_t kBase = 0x8C010000u;
constexpr uint32_t kStart = 0x00040001u;                         // FPSCR as the console starts: singles, one register at a time

struct Guest : Assembler {
    Guest() : Assembler(kBase, Profile::sh4) {}
    void write_fpscr(uint32_t value, Reg by = r1) { literal(value, by); op(Op::lds_fpscr, 0, by); }
    void toggle_sz() { op(Op::fschg); }
    // An instruction that depends on both bits' neighbours: which one it is makes no difference to the analysis, so the tests have a sum here and a move there. Gives its address.
    uint32_t sum() { const uint32_t at = here(); op(Op::fadd, 1, 2); return at; }
    uint32_t move() { const uint32_t at = here(); op(Op::fmov_reg, 2, 4); return at; }
    void leave() { pop_pr(); rts(); nop(); }
};

Looked followed(Guest& a, Config config = {}) {
    Looked l = look(a.program("modes"), std::move(config));
    CHECK_CLEAN(l);
    recomp::follow_modes(l.program, l.config, l.analysis);
    return l;
}
char letter(Mode m) { return m == Mode::clear ? '0' : m == Mode::set ? '1' : '?'; }
// In whatever function has the instruction; the tests have none that is in two.
std::string modes_at(const Looked& l, uint32_t address) {
    for (const GuestFunction& f : l.analysis.functions) {
        const auto at = f.modes.find(address);
        if (at != f.modes.end()) return {letter(at->second.pr), letter(at->second.sz)};
    }
    return "??";
}
void expect(const Looked& l, uint32_t address, const std::string& modes, int line) {
    ++nue_test::checks();
    const std::string got = modes_at(l, address);
    if (got == modes) return;
    ++nue_test::failures();
    std::printf("  FAIL tool_modes.cpp:%d: at %08X: %s, expected %s\n", line, unsigned(address), got.c_str(), modes.c_str());
}
#define EXPECT(looked, address, modes) expect(looked, address, modes, __LINE__)

}  // namespace

TEST_CASE(constants_and_toggles) {
    Guest a;
    a.function("start");
    const uint32_t before = a.sum();
    a.write_fpscr(kStart);
    const uint32_t first = a.sum();
    a.toggle_sz();
    const uint32_t pairs = a.move(), beside = a.sum();
    a.op(Op::frchg);                                             // the other bank: no matter
    const uint32_t still = a.move();
    a.toggle_sz();
    const uint32_t ones = a.move();
    // As GCC and Hitachi's compiler switch to doubles: the bit is made, and FPSCR goes through a register.
    a.op(Op::sts_fpscr, r1); a.mov(8, r2); a.op(Op::shll16, r2); a.op(Op::xor_, r1, r2); a.op(Op::lds_fpscr, 0, r1);
    const uint32_t doubles = a.sum();
    a.literal(~kFpscrPr, r3); a.op(Op::sts_fpscr, r1); a.op(Op::and_, r1, r3); a.op(Op::lds_fpscr, 0, r1);
    const uint32_t singles = a.sum();
    a.op(Op::mov_imm, r0, 0, 16); a.op(Op::shll16, r0); a.op(Op::sts_fpscr, r1); a.op(Op::or_, r0, r1); a.op(Op::lds_fpscr, 0, r0);
    a.rts();
    const uint32_t slot = a.move();
    a.pool();
    const Looked l = followed(a);
    EXPECT(l, before, "??");                                     // the program can be entered in any mode
    CHECK(!l.need(kBase).modes.count(before));                   // and nothing is said about it
    EXPECT(l, first, "00");
    EXPECT(l, pairs, "01");
    EXPECT(l, beside, "01");
    EXPECT(l, still, "01");
    EXPECT(l, ones, "00");
    EXPECT(l, doubles, "10");
    EXPECT(l, singles, "00");
    EXPECT(l, slot, "01");
}

TEST_CASE(one_bit_of_two) {
    Guest a;
    a.function("start");
    a.literal(kFpscrPr, r2); a.op(Op::sts_fpscr, r1); a.op(Op::or_, r1, r2); a.op(Op::lds_fpscr, 0, r1);
    const uint32_t doubles = a.sum();
    a.toggle_sz(); a.toggle_sz();
    const uint32_t same = a.move();
    a.op(Op::lds_l_fpscr, 0, r4);                                // from memory: anything
    const uint32_t lost = a.sum();
    a.literal(~(kFpscrSz | kFpscrPr), r3); a.op(Op::sts_fpscr, r1); a.op(Op::and_, r1, r3); a.op(Op::lds_fpscr, 0, r1);
    const uint32_t both = a.move();
    a.rts(); a.nop();
    a.pool();
    const Looked l = followed(a);
    EXPECT(l, doubles, "1?");
    EXPECT(l, same, "1?");
    EXPECT(l, lost, "??");
    EXPECT(l, both, "00");
}

TEST_CASE(loops_and_branches) {
    Guest a;
    a.function("start");
    a.write_fpscr(kStart);
    const auto loop = a.bound();
    const uint32_t head = a.sum();
    a.toggle_sz();
    const uint32_t inside = a.move();
    a.toggle_sz();
    a.dt(r5); a.bf(loop);
    const uint32_t behind = a.move();
    const auto turning = a.bound();                              // every turn changes it once
    const uint32_t either = a.move(), known = a.sum();
    a.dt(r5); a.bf_s(turning); a.toggle_sz();
    const uint32_t after = a.move();
    a.write_fpscr(kStart, r2);
    const auto end = a.label(), other = a.label();
    a.tst(r4, r4); a.bt(other);
    a.toggle_sz();
    const uint32_t one_way = a.move();
    a.bra(end); a.toggle_sz();                                   // the slot puts it back
    a.bind(other);
    const uint32_t other_way = a.move();
    a.bind(end);
    const uint32_t together = a.move();
    a.rts(); a.nop();
    a.pool();
    const Looked l = followed(a);
    EXPECT(l, head, "00");
    EXPECT(l, inside, "01");
    EXPECT(l, behind, "00");
    EXPECT(l, either, "0?");
    EXPECT(l, known, "0?");
    EXPECT(l, after, "0?");
    EXPECT(l, one_way, "01");
    EXPECT(l, other_way, "00");
    EXPECT(l, together, "00");
}

TEST_CASE(calls) {
    Guest a;
    const auto leaf = a.label(), toggles = a.label(), keeps = a.label(), given = a.label(), inner = a.label(), doubles = a.label();
    a.function("start");
    a.push_pr();
    a.write_fpscr(kStart);
    a.bsr(leaf); a.nop();
    const uint32_t after_leaf = a.move();
    a.bsr(toggles); a.nop();
    const uint32_t after_toggle = a.move();
    a.bsr(keeps); a.nop();                                       // it pushes a floating point register, 8 bytes now, and FPSCR
    const uint32_t after_keeping = a.move();
    a.literal(toggles, r2); a.jsr(r2); a.nop();
    const uint32_t back = a.move();
    a.bsr(keeps); a.nop();                                       // 4 bytes this time
    const uint32_t after_both = a.move();
    a.bsr(inner); a.toggle_sz();                                 // the slot runs before the function begins
    const uint32_t behind_slot = a.move();
    a.literal(kStart | kFpscrPr, r4); a.bsr(given); a.nop();
    const uint32_t after_given = a.sum();
    a.bsr(doubles); a.nop();
    a.write_fpscr(kStart);
    a.leave();
    a.pool();

    a.bind(leaf); a.function("leaf");
    const uint32_t in_leaf = a.sum();
    a.rts(); a.nop();
    a.bind(toggles); a.function("toggles");
    a.rts(); a.toggle_sz();
    a.bind(keeps); a.function("keeps");
    a.op(Op::fmov_store_dec, r15, 12); a.push_pr(); a.op(Op::sts_l_fpscr, r15);
    const uint32_t in_keeps = a.sum();
    a.write_fpscr(kStart | kFpscrPr, r3);
    const uint32_t changed = a.sum();
    a.bsr(leaf); a.nop();
    a.op(Op::lds_l_fpscr, 0, r15); a.pop_pr();
    const uint32_t popped = a.here();
    a.op(Op::fmov_load_inc, 12, r15);
    a.rts(); a.nop();
    a.pool();
    a.bind(given); a.function("given");                          // void set_fpscr(unsigned)
    a.rts(); a.op(Op::lds_fpscr, 0, r4);
    a.bind(inner); a.function("inner");
    const uint32_t in_inner = a.move();
    a.rts(); a.nop();
    a.bind(doubles); a.function("doubles");
    const uint32_t in_doubles = a.sum();
    a.rts(); a.nop();
    const Looked l = followed(a);
    EXPECT(l, after_leaf, "00");
    EXPECT(l, after_toggle, "01");
    EXPECT(l, after_keeping, "01");
    EXPECT(l, back, "00");
    EXPECT(l, after_both, "00");
    EXPECT(l, behind_slot, "01");
    EXPECT(l, after_given, "10");
    EXPECT(l, in_leaf, "?0");                                    // called with singles, and by `keeps` with doubles
    EXPECT(l, in_keeps, "0?");                                   // called with either SZ
    EXPECT(l, changed, "10");
    EXPECT(l, popped, "0?");
    EXPECT(l, in_inner, "01");
    EXPECT(l, in_doubles, "10");
}

// What a call through a pointer does is what every function does whose address somebody can have.
TEST_CASE(pointers) {
    enum Where { nowhere, in_data, in_a_register, as_an_argument, one_of_two };
    for (const Where where : {nowhere, in_data, in_a_register, as_an_argument, one_of_two}) {
        Guest a;
        const auto toggles = a.label(), harmless = a.label(), direct = a.label();
        a.function("start");
        a.push_pr();
        a.write_fpscr(kStart);
        if (where == in_a_register) { a.literal(toggles, r2); a.store(32, r2, r5); }
        a.load(32, r4, r0); a.jsr(r0); a.nop();
        const uint32_t after = a.move();
        if (where == as_an_argument) { a.literal(toggles, r4); a.bsr(direct); a.nop(); }
        if (where == one_of_two) {
            const auto l1 = a.label(), l2 = a.label();
            a.write_fpscr(kStart);
            a.tst(r5, r5); a.bt(l1); a.literal(toggles, r3); a.bra(l2); a.nop();
            a.bind(l1); a.literal(harmless, r3);
            a.bind(l2); a.jsr(r3); a.nop();
        }
        a.write_fpscr(kStart);
        a.bsr(toggles); a.nop(); a.bsr(direct); a.nop();         // seen being called, whatever the case
        a.leave();
        a.pool();
        a.bind(toggles); a.function("toggles");
        a.rts(); a.toggle_sz();
        a.bind(harmless); a.function("harmless");
        const uint32_t in_harmless = a.move();
        a.rts(); a.nop();
        a.bind(direct); a.function("direct");
        a.rts(); a.nop();
        a.align(4);
        a.address(harmless);
        if (where == in_data) a.address(toggles);
        const Looked l = followed(a);
        EXPECT(l, after, where == nowhere ? "00" : "0?");
        EXPECT(l, in_harmless, "00");                            // the pointer is called in one mode only
    }
}

TEST_CASE(who_comes_from_elsewhere) {
    Guest a;
    const auto away = a.label(), forever = a.label();
    a.function("start");
    a.push_pr();
    a.write_fpscr(kStart);
    a.bsr(away); a.nop();
    const uint32_t behind_switch = a.move();                     // somebody else comes back to here, and FPSCR is his
    a.write_fpscr(kStart);
    const uint32_t before_trap = a.move();
    a.op(Op::trapa, 0, 0, 3);
    const uint32_t behind_trap = a.move();
    a.write_fpscr(kStart);
    a.bsr(forever); a.nop();
    const uint32_t behind_forever = a.move();
    a.leave();
    a.pool();
    a.bind(away); a.function("away");                            // as a task switch: it goes to an address from another stack
    a.op(Op::lds_l_pr, 0, r5); a.rts(); a.nop();
    a.bind(forever); a.function("forever");
    const auto loop = a.bound();
    const uint32_t in_loop = a.move();
    a.bra(loop); a.nop();
    a.function("nobody_calls_this");
    const uint32_t from_outside = a.move();
    a.toggle_sz();
    const uint32_t other_way = a.move();
    a.rts(); a.nop();
    const Looked l = followed(a);
    EXPECT(l, behind_switch, "??");
    EXPECT(l, before_trap, "00");
    EXPECT(l, behind_trap, "??");
    EXPECT(l, in_loop, "00");
    EXPECT(l, behind_forever, "??");
    EXPECT(l, from_outside, "??");
    EXPECT(l, other_way, "??");
}

TEST_CASE(tables_tails_and_returns_by_hand) {
    Guest a;
    const auto table = a.label(), c0 = a.label(), c1 = a.label(), c2 = a.label(), other = a.label(), tail = a.label(), by_hand = a.label(), pick = a.label();
    a.function("start");
    a.push_pr();
    a.write_fpscr(kStart);
    a.bsr(by_hand); a.nop();
    const uint32_t after_by_hand = a.move();
    a.write_fpscr(kStart, r2);
    a.bsr(pick); a.nop();
    const uint32_t after_pick = a.move();
    a.leave();
    a.pool();
    a.bind(by_hand); a.function("by_hand");                      // sts pr,r1 ... jmp @r1
    a.op(Op::sts_pr, r1); a.toggle_sz(); a.jmp(r1); a.nop();
    a.align(4);                                                  // the table lies right behind the slot of the `braf`, which counts from there
    a.bind(pick); a.function("pick");
    a.mov(3, r1); a.cmp_hs(r1, r4); a.bt(other); a.mov(r4, r0); a.shll(r0); a.mov(r0, r1); a.mova(table); a.load_r0(16, r1, r0); a.braf(r0); a.toggle_sz();
    a.bind(table);
    const uint32_t from = a.here();
    a.distance(c0, from); a.distance(c1, from); a.distance(c2, from);
    a.bind(c0);
    const uint32_t in_c0 = a.move();
    a.rts(); a.nop();
    a.bind(c1); a.bra(tail); a.toggle_sz();
    a.bind(c2); a.toggle_sz();
    const uint32_t in_c2 = a.move();
    a.rts(); a.toggle_sz();
    a.bind(other); a.rts(); a.toggle_sz();
    a.bind(tail); a.function("tail");
    const uint32_t in_tail = a.move();
    a.rts(); a.toggle_sz();
    const Looked l = followed(a);
    EXPECT(l, after_by_hand, "01");
    EXPECT(l, in_c0, "01");
    EXPECT(l, in_c2, "00");
    EXPECT(l, in_tail, "00");
    EXPECT(l, after_pick, "01");                                 // whatever way it took
}

TEST_CASE(the_other_processor_and_nothing_at_all) {
    Assembler a(0x06004000, Profile::sh2);
    a.function("start");
    a.rts(); a.nop();
    Looked l = look(a.program("none"));
    recomp::follow_modes(l.program, l.config, l.analysis);
    CHECK(l.need(0x06004000).modes.empty());
    Program nothing;
    nothing.profile = Profile::sh4;
    recomp::Analysis empty;
    recomp::follow_modes(nothing, {}, empty);
    CHECK(empty.functions.empty());
}

// A pool word that the program changes is no constant, for the emitter and here.
TEST_CASE(literals_that_change) {
    Guest a;
    a.function("start");
    a.write_fpscr(kStart);
    const uint32_t at = a.move();
    a.rts(); a.nop();
    a.pool();
    CHECK(modes_at(followed(a), at) == "00");
    Guest b;
    b.function("start");
    b.write_fpscr(kStart);
    b.move(); b.rts(); b.nop();
    b.pool();
    SectionConfig section;
    section.literals_change = true;
    CHECK(modes_at(followed(b, about("modes", section)), at) == "??");
}

TEST_MAIN_BEGIN
RUN(constants_and_toggles);
RUN(one_bit_of_two);
RUN(loops_and_branches);
RUN(calls);
RUN(pointers);
RUN(who_comes_from_elsewhere);
RUN(tables_tails_and_returns_by_hand);
RUN(the_other_processor_and_nothing_at_all);
RUN(literals_that_change);
TEST_MAIN_END
