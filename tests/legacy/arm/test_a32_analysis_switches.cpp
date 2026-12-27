// The analysis of computed jumps: every form of a32/switches/code.hpp on two processors, and what is said when nothing tells how long a table is.
#include "a32/switches/analysis.hpp"
#include "a32/switches/code.hpp"

using namespace analysis_test;

static void forms(Isa isa) {
    const switch_test::Switches s = switch_test::switches(isa);
    const Found f = analysed(s.program);
    CHECK(f.clean());
    CHECK_EQ(s.forms.size(), size_t(28));
    for (const switch_test::Form& form : s.forms) {
        CHECK(form.jump >= (form.key & ~1u) && form.targets.size() >= 3);
        const int before = nue_test::failures();
        const a32::Site* const site = f.site(form.key, form.jump);
        CHECK(site && site->way == Way::Switch);
        if (site) CHECK(site->targets == form.targets);
        const a32::CodeFunction* const function = f.at(form.key);
        CHECK(function != nullptr);
        if (function) for (const uint32_t t : form.targets) CHECK(function->code.count(t & ~1u) == 1);
        if (function) for (const auto& [at, bytes] : function->data) for (const auto& [pc, i] : function->code) CHECK(i.end() <= at || pc >= at + bytes);         // no table was read as code
        if (nue_test::failures() == before) continue;
        std::printf("  ... in %s, jump at %08X\n", form.name.c_str(), form.jump);
        if (site) for (const uint32_t t : site->targets) std::printf("      %08X\n", t);
    }
}
TEST_CASE(every_form_v4t) { forms(Isa::V4T); }
TEST_CASE(every_form_v5te) { forms(Isa::V5TE); }

TEST_CASE(helpers_come_back_at_landings) {
    const switch_test::Switches s = switch_test::switches(Isa::V5TE);
    Options none;
    none.landings = Landings::None;                                     // these are needed all the same
    const Found f = analysed(s.program, none);
    int seen = 0;
    for (const switch_test::Form& form : s.forms) {
        const bool call = form.name.rfind("t_call_", 0) == 0;
        std::vector<uint32_t> expected;
        if (call) { ++seen; expected = form.targets; std::sort(expected.begin(), expected.end()); }
        CHECK(f.landings(form.key) == expected);
    }
    CHECK_EQ(seen, 4);
}

TEST_CASE(a_far_branch_is_part_of_the_function) {
    const switch_test::Switches s = switch_test::switches(Isa::V4T);
    const Found f = analysed(s.program);
    for (const switch_test::Form& form : s.forms) {
        if (form.name != "t_far_default") continue;
        const uint32_t start = form.key & ~1u;
        CHECK(f.way(form.key, start + 6) == Way::Jump);                 // the bl
        const uint32_t to = f.target(form.key, start + 6);
        CHECK(f.has(form.key, to & ~1u));
        CHECK(f.at(to) == nullptr);                                     // no function of its own
        CHECK_EQ(int(f.way(form.key, f.at(form.key)->code.rbegin()->first)), int(Way::Return));
    }
}

// A table that nothing counts: a problem that has the lines for the options, and with them the switch is there.
TEST_CASE(no_bound) {
    A32Asm a(kBase);
    a.label("f");
    a.nop();
    a.mem(Mem::LDR, 15, 15, reg(0, LSL, 2));                            // 4
    a.nop();
    for (const char* c : {"c0", "c1", "c2"}) a.word_of(c);
    for (const char* c : {"c0", "c1", "c2"}) { a.label(c); a.mov(0, imm(1)); a.bx(14); }
    const Program p = program(a, Isa::V4T);
    Options o;
    o.entries = {kBase};
    const Found f = analysed(p, o);
    CHECK_EQ(f.unit.problems.size(), size_t(1));
    CHECK(f.problem("ldr pc, [pc, r0, lsl #2]"));
    const std::string lines = "[[switch]]\nat = 0x08000004\ntargets = [0x" + hex(a.address("c0")) + ", 0x" + hex(a.address("c1")) + ", 0x" + hex(a.address("c2")) + "]";
    CHECK(f.problem(lines));
    CHECK(f.way(kBase, kBase + 4) == Way::Switch);                      // with allow_problems it goes to what was found, and stops elsewhere

    o.switches[kBase + 4] = {a.address("c0"), a.address("c2")};
    const Found told = analysed(p, o);
    CHECK(told.clean());
    CHECK_EQ(told.site(kBase, kBase + 4)->targets.size(), size_t(2));
    CHECK(!told.has(kBase, a.address("c1")));
}

// A comparison that allows more than the table has: the table ends where its first case begins.
TEST_CASE(a_loose_bound) {
    A32Asm a(kBase);
    a.cmp(0, imm(200));
    a.mem(Mem::LDR, 15, 15, reg(0, LSL, 2), At::Offset, true, LS);      // 4
    a.b("d");
    for (const char* c : {"c0", "c1", "c2"}) a.word_of(c);
    for (const char* c : {"c0", "c1", "c2"}) { a.label(c); a.mov(0, imm(1)); a.bx(14); }
    a.label("d");
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {kBase});
    CHECK(f.clean());
    CHECK_EQ(f.site(kBase, kBase + 4)->targets.size(), size_t(3));
}

// The two ways that lead to the jump compared with different numbers: the larger one counts.
TEST_CASE(bounds_that_meet) {
    A32Asm a(kBase);
    a.cmp(1, imm(0));
    a.b("small", EQ);
    a.cmp(0, imm(3));
    a.b("d", HI);
    a.b("go");
    a.label("small");
    a.cmp(0, imm(1));
    a.b("d", HI);
    a.label("go");
    const uint32_t jump = a.here();
    a.mem(Mem::LDR, 15, 15, reg(0, LSL, 2));
    a.nop();
    for (const char* c : {"c0", "c1", "c2", "c3"}) a.word_of(c);
    a.word(0xFFFFFFFF);
    for (const char* c : {"c0", "c1", "c2", "c3"}) { a.label(c); a.mov(0, imm(1)); a.bx(14); }
    a.label("d");
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {kBase});
    CHECK(f.clean());
    CHECK_EQ(f.site(kBase, jump)->targets.size(), size_t(4));
}

// The number changes between the comparison and the jump: the bound is gone, and what the table says without it is only a proposal.
TEST_CASE(a_stale_bound) {
    A32Asm a(kBase);
    a.cmp(0, imm(1));
    a.b("d", HI);
    a.ldr(0, 1);
    const uint32_t jump = a.here();
    a.mem(Mem::LDR, 15, 15, reg(0, LSL, 2));
    a.nop();
    for (const char* c : {"c0", "c1", "c2", "c3"}) a.word_of(c);
    for (const char* c : {"c0", "c1", "c2", "c3"}) { a.label(c); a.mov(0, imm(1)); a.bx(14); }
    a.label("d");
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {kBase});
    CHECK(f.problem("at = 0x" + hex(jump)));
    CHECK_EQ(f.site(kBase, jump)->targets.size(), size_t(4));
}

// Pointers to functions in a table: calls and tail calls, whose targets become functions. With a bound they are certain, without they are guesses.
TEST_CASE(tables_of_functions) {
    for (const bool counted : {true, false}) {
        A32Asm a(kBase);
        a.label("f");
        if (counted) { a.cmp(0, imm(2)); a.bx(14, HI); }
        a.ldr_lit(3, "table_pointer");
        a.mem(Mem::LDR, 3, 3, reg(0, LSL, 2));
        const uint32_t jump = a.here();
        a.bx(3);
        a.label("table_pointer");
        a.word_of("table");
        for (int k = 0; k < 0x500; ++k) a.word(0);                      // the table is far from the code
        for (const char* c : {"g0", "g1", "g2"}) {
            a.label(c);
            a.push(0x4010);
            a.mov(0, imm(1));
            a.pop(0x4010);
            a.bx(14);
        }
        a.label("table");
        for (const char* c : {"g0", "g1", "g2"}) a.word_of(c);
        a.word(0);
        const Found f = analysed(a, Isa::V4T, {kBase});
        CHECK(f.clean());
        CHECK(f.way(kBase, jump) == Way::Jump);
        for (const char* c : {"g0", "g1", "g2"}) {
            const a32::CodeFunction* const g = f.at(a.address(c));
            CHECK(g != nullptr);
            if (g) CHECK_EQ(g->guess, !counted);
        }
    }
}

// Arithmetic on pc that nothing explains.
TEST_CASE(a_jump_that_is_computed) {
    A32Asm a(kBase);
    a.ldr(1, 0);
    a.add(15, 15, reg(1));                                              // 4
    a.nop();
    a.bx(14);
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(f.problem("at = 0x08000004\ntargets = []"));
    CHECK(f.way(kBase, kBase + 4) == Way::Jump);
}

TEST_MAIN_BEGIN
    RUN(every_form_v4t);
    RUN(every_form_v5te);
    RUN(helpers_come_back_at_landings);
    RUN(a_far_branch_is_part_of_the_function);
    RUN(no_bound);
    RUN(a_loose_bound);
    RUN(bounds_that_meet);
    RUN(a_stale_bound);
    RUN(tables_of_functions);
    RUN(a_jump_that_is_computed);
TEST_MAIN_END
