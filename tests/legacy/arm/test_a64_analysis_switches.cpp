// Computed jumps of 64-bit code: every form that src/legacy/arm/a64/analyse/README.md names, as a compiler writes it, held against labels.
#include "a64/switches/analysis.hpp"

using namespace a64_test;

namespace {

std::vector<std::string> names(uint32_t count) { std::vector<std::string> out; for (uint32_t k = 0; k < count; ++k) out.push_back("c" + std::to_string(k)); return out; }

struct Switch : Guest {
    Switch() { label("f"); }
    void cases(uint32_t count) {
        for (const std::string& n : names(count)) { label(n); movz(0, 100 + here() / 4 % 50); ret(); }
        label("default");
        movz(0, 0);
        ret();
        label("end");
    }
    void jump(uint32_t n) { label("br"); br(n); }
};

// The function f of g has one computed jump, to `to` and nowhere else, and is one function; with its size known and without.
void expect(Guest& g, const std::vector<std::string>& to, const char* file, int line) {
    const Program with = g.program({{"f", "end"}});
    Program without = with;
    without.functions[0].size = 0;
    for (const Program& p : {with, without}) {
        const Found r = analysed(p);
        const uint32_t f = g.offset("f"), br = g.offset("br");
        const bool good = r.clean() && r.way(f, br) == Way::Switch && same(r.targets(f, br), places(g, to)) && same(r.starts(), {f}) && r.size(f) == g.offset("end") - f;
        if (!good) std::printf("  in the function of %s:%d, %s\n", file, line, p.functions[0].size ? "whose size is known" : "without a size");
        CHECK(good);
    }
}
#define EXPECT(g, ...) expect(g, __VA_ARGS__, __FILE__, __LINE__)

}  // namespace

// ---- tables of distances: clang
TEST_CASE(bytes_from_a_place_in_the_code) {
    Switch g;
    g.cbz(1, "c4");                                                         // the only way to c4
    g.cmp_w(0, 5);
    g.b_cond("default", HI);
    g.mov_w(8, 0);
    g.place_of(9, "table");
    g.adr(10, "c0");
    g.ldrb_x(11, 9, 8);
    g.add_lsl(10, 10, 11, 2);
    g.jump(10);
    g.cases(6);
    g.rodata("table", 1, 2, "c0", {"c0", "c3", "default", "c1", "c5", "c2"});
    g.rodata("next", 1, 2, "c0", {"c4", "c4", "c4", "c4"});                 // another table right behind it
    EXPECT(g, {"c0", "c1", "c2", "c3", "c5", "default"});
}
TEST_CASE(halves_from_a_place_in_the_code) {
    Switch g;
    g.cmp_w(0, 4);
    g.b_cond("default", HS);
    g.place_of(9, "table");
    g.mov_w(8, 0);
    g.adr(10, "c0");
    g.ldrh_x(11, 9, 8);
    g.add_lsl(10, 10, 11, 2);
    g.jump(10);
    g.cases(4);
    g.rodata("table", 2, 2, "c0", names(4));
    EXPECT(g, names(4));
}
TEST_CASE(words_from_the_table) {
    Switch g;
    g.sub_w(8, 0, 10);                                                      // the numbers begin at 10
    g.cmp_w(8, 4);
    g.b_cond("default", HI);
    g.place_of(9, "table");
    g.ldrsw_x(8, 9, 8);
    g.add_reg(9, 8, 9);
    g.jump(9);
    g.cases(5);
    g.rodata("table", 4, 0, "table", names(5));
    EXPECT(g, names(5));
}
TEST_CASE(a_table_in_the_code) {
    Switch g;
    g.cmp_w(0, 6);
    g.b_cond("default", HI);
    g.adr(9, "table");
    g.ldrb_w(8, 9, 0);
    g.adr(10, "br");
    g.add_lsl(10, 10, 8, 2);
    g.jump(10);
    g.table_here("table", 1, 2, "br", names(7));
    g.cases(7);
    EXPECT(g, names(7));
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK_EQ(r.analysis.constants.count(g.offset("table")), size_t(1));
    CHECK_EQ(r.analysis.constants.size(), size_t(7));
}

// ---- GCC
TEST_CASE(signed_bytes) {
    Switch g;
    g.label("c0");                                                          // a case that stands before the jump
    g.cmp_w(0, 3);
    g.b_cond("default", HI);
    g.place_of(1, "table");
    g.ldrb_w(1, 1, 0);
    g.adr(2, "base");
    g.add_sxtb2(1, 2, 1);
    g.jump(1);
    g.label("base");
    for (const char* n : {"c1", "c2"}) { g.label(n); g.movz(0, 7); g.ret(); }
    g.label("default");
    g.ret();
    g.label("end");
    g.rodata("table", 1, 2, "base", {"c1", "c0", "c2", "default"});
    EXPECT(g, {"c0", "c1", "c2", "default"});
}
TEST_CASE(signed_halves) {
    Switch g;
    g.cmp_w(0, 3);
    g.b_cond("default", HI);
    g.place_of(1, "table");
    g.ldrh_w(1, 1, 0);
    g.adr(2, "c0");
    g.add_sxth2(1, 2, 1);
    g.jump(1);
    g.cases(4);
    g.rodata("table", 2, 2, "c0", names(4));
    EXPECT(g, names(4));
}
TEST_CASE(sign_by_the_load) {
    Switch g;
    g.cmp_x(0, 2);
    g.b_cond("default", HI);
    g.place_of(1, "table");
    g.ldrsh_x(1, 1, 0);
    g.adr(2, "c1");
    g.add_lsl(1, 2, 1, 2);
    g.jump(1);
    g.cases(3);
    g.rodata("table", 2, 2, "c1", names(3));                                // c0 is a number below zero
    EXPECT(g, names(3));
}

// ---- tables of addresses, which the loader writes
TEST_CASE(addresses) {
    Switch g;
    g.cmp_w(0, 4);
    g.b_cond("default", HI);
    g.mov_w(8, 0);
    g.place_of(9, "table");
    g.ldr_index(8, 9, 8);
    g.jump(8);
    g.cases(5);
    g.pointers("table", names(5));
    EXPECT(g, names(5));
}
// goto *labels[*code++], with the jump repeated behind every operation: nothing says how many there are.
TEST_CASE(threaded_interpreter) {
    Guest g;
    g.label("f");
    g.place_of(20, "labels");
    const auto next = [&](const char* name) {
        g.ldrb(8, 1);
        g.add(1, 1, 1);
        g.ldr_index(8, 20, 8);
        g.label(name);
        g.br(8);
    };
    next("br");
    g.label("c0");
    g.add(0, 0, 1);
    next("br0");
    g.label("c1");
    g.add(0, 0, 2);
    next("br1");
    g.label("c2");
    g.ret();
    g.label("end");
    g.pointers("labels", {"c0", "c1", "c2"});
    g.pointers("others", {"g", "g"});
    g.label("g");
    g.ret();
    const Found r = analysed(g.program({{"f", "end"}}));
    const uint32_t f = g.offset("f");
    CHECK(r.clean());
    for (const char* const br : {"br", "br0", "br1"}) CHECK(same(r.targets(f, g.offset(br)), places(g, names(3))));
    CHECK(r.note("nothing before this jump says how long its table is"));
    CHECK(same(r.starts(), places(g, {"f", "g"})));
    CHECK(r.has(g.offset("g")) && r.at(g.offset("g"))->guess);
    CHECK(r.has(f) && !r.at(f)->guess);
}

// ---- bounds
TEST_CASE(the_switch_is_where_the_branch_goes) {
    Switch g;
    g.cmp_w(0, 3);
    g.b_cond("switch", LS);
    g.movz(0, 9);
    g.ret();
    g.label("switch");
    g.place_of(9, "table");
    g.mov_w(8, 0);
    g.ldrsw_x(8, 9, 8);
    g.add_reg(9, 9, 8);
    g.jump(9);
    g.cases(4);
    g.rodata("table", 4, 0, "table", {"c0", "c1", "c2", "c3"});
    Found r = analysed(g.program({{"f", "end"}}));
    CHECK(r.clean());
    CHECK(same(r.targets(g.offset("f"), g.offset("br")), places(g, names(4))));
}
TEST_CASE(two_conditions_in_one) {
    Switch g;
    g.cmp_w(1, 0);
    g.ccmp_w(0, 5, 2, NE);                                                  // w1 != 0 and w0 <= 5, else flags that mean "higher"
    g.b_cond("default", HI);
    g.place_of(9, "table");
    g.ldrb_w(8, 9, 0);
    g.adr(10, "c0");
    g.add_lsl(8, 10, 8, 2);
    g.jump(8);
    g.cases(6);
    g.rodata("table", 1, 2, "c0", names(6));
    EXPECT(g, names(6));
}
TEST_CASE(signed_comparisons) {
    Switch g;
    g.cmp_w(0, 0);
    g.b_cond("default", LT);
    g.cmp_w(0, 3);
    g.b_cond("default", GT);
    g.place_of(9, "table");
    g.ldrsw_w(8, 9, 0);
    g.add_reg(8, 8, 9);
    g.jump(8);
    g.cases(4);
    g.rodata("table", 4, 0, "table", names(4));
    EXPECT(g, names(4));
}
TEST_CASE(a_mask) {
    Switch g;
    g.and_low_w(8, 0, 2);
    g.place_of(9, "table");
    g.ldrb_x(8, 9, 8);
    g.adr(10, "c0");
    g.add_lsl(8, 10, 8, 2);
    g.jump(8);
    g.cases(4);
    g.rodata("table", 1, 2, "c0", names(4));
    const Found r = analysed(g.program({{"f", "end"}}));
    CHECK(r.clean());
    CHECK(same(r.targets(g.offset("f"), g.offset("br")), places(g, names(4))));
}
TEST_CASE(a_minimum) {
    Switch g;
    g.movz_w(9, 4);
    g.cmp_w(0, 4);
    g.csel_w(8, 0, 9, LO);                                                  // everything from 4 on is one case
    g.place_of(9, "table");
    g.ldrb_x(8, 9, 8);
    g.adr(10, "c0");
    g.add_lsl(8, 10, 8, 2);
    g.jump(8);
    g.cases(5);
    g.rodata("table", 1, 2, "c0", names(5));
    const Found r = analysed(g.program({{"f", "end"}}));
    CHECK(r.clean());
    CHECK(same(r.targets(g.offset("f"), g.offset("br")), places(g, names(5))));
}
TEST_CASE(one_of_two_places) {
    Switch g;
    g.adr(8, "c0");
    g.adr(9, "c1");
    g.cmp_w(0, 7);
    g.csel(8, 8, 9, EQ);
    g.jump(8);
    g.cases(2);
    const Found r = analysed(g.program({{"f", "end"}}));
    CHECK(r.clean());
    CHECK(same(r.targets(g.offset("f"), g.offset("br")), places(g, names(2))));
}

// ---- what stands far from the jump
TEST_CASE(the_table_is_known_since_before_the_loop) {
    Guest g;
    g.label("f");
    g.stp_pre(29, 30, 31, -48);
    g.stp(19, 20, 31, 16);
    g.str(21, 31, 32);
    g.mov(19, 0);
    g.place_of(20, "table");
    g.adr(21, "c0");
    g.label("loop");
    g.ldrb(8, 19);
    g.cmp_w(8, 3);
    g.b_cond("out", HI);
    g.ldrb_x(8, 20, 8);
    g.add_lsl(8, 21, 8, 2);
    g.label("br");
    g.br(8);
    g.label("c0");
    g.bl("g");                                                              // keeps x19 to x28
    g.b("next");
    g.label("c1");
    g.add(19, 19, 2);
    g.b("loop");
    g.label("c2");
    g.label("next");
    g.add(19, 19, 1);
    g.b("loop");
    g.label("out");
    g.ldr(21, 31, 32);
    g.ldp(19, 20, 31, 16);
    g.ldp_post(29, 30, 31, 48);
    g.ret();
    g.label("end");
    g.label("g");
    g.ret();
    g.rodata("table", 1, 2, "c0", {"c0", "c1", "c2", "out"});
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(same(r.targets(g.offset("f"), g.offset("br")), places(g, {"c0", "c1", "c2", "out"})));
    CHECK(same(r.starts(), places(g, {"f", "g"})));
    CHECK_EQ(r.size(g.offset("f")), g.offset("end") - g.offset("f"));
}
TEST_CASE(the_index_waits_on_the_stack) {                                   // clang -O0
    Switch g;
    g.sub(31, 31, 16);
    g.str_w(0, 31, 12);
    g.ldr_w(8, 31, 12);
    g.mov_w(8, 8);
    g.str(8, 31, 0);
    g.subs_w(8, 8, 4);
    g.b_cond("default", HI);
    g.ldr(11, 31, 0);
    g.place_of(10, "table");
    g.ldrsw_x(9, 10, 11);
    g.add_reg(9, 9, 10);
    g.jump(9);
    g.cases(5);
    g.rodata("table", 4, 0, "table", names(5));
    EXPECT(g, names(5));
}
TEST_CASE(a_switch_in_a_case_of_another) {
    Guest g;
    g.label("f");
    g.place_of(9, "table");
    g.place_of(10, "inner");                                                // of the second one, already here
    g.cmp_w(0, 2);
    g.b_cond("default", HI);
    g.ldrsw_w(8, 9, 0);
    g.add_reg(8, 8, 9);
    g.label("br");
    g.br(8);
    g.label("c0");
    g.cmp_w(1, 3);
    g.b_cond("default", HI);
    g.ldrsw_w(8, 10, 1);
    g.add_reg(8, 8, 10);
    g.label("br2");
    g.br(8);
    for (const char* n : {"c1", "c2", "d0", "d1", "d2"}) { g.label(n); g.movz(0, 7); g.ret(); }
    g.label("default");
    g.ret();
    g.rodata("table", 4, 0, "table", {"c0", "c1", "c2"});
    g.rodata("inner", 4, 0, "inner", {"d0", "d1", "d2", "c1"});
    const Found r = analysed(g.program({{"f", ""}}));
    CHECK(r.clean());
    CHECK(same(r.targets(g.offset("f"), g.offset("br")), places(g, {"c0", "c1", "c2"})));
    CHECK(same(r.targets(g.offset("f"), g.offset("br2")), places(g, {"d0", "d1", "d2", "c1"})));
}

// ---- jumps that are none of these
TEST_CASE(calls_that_end_a_function) {
    Guest g;
    g.label("method");
    g.ldr(8, 0);
    g.ldr(1, 8, 16);
    g.br(1);
    g.label("by_number");                                                   // a table of functions, and a bound: nothing says that nobody writes there
    g.cmp_w(0, 1);
    g.b_cond("none", HI);
    g.place_of(9, "functions");
    g.mov_w(8, 0);
    g.ldr_index(8, 9, 8);
    g.label("br");
    g.br(8);
    g.label("none");
    g.ret();
    g.label("one");
    g.movz(0, 1);
    g.ret();
    g.label("two");
    g.movz(0, 2);
    g.ret();
    g.label("far");                                                         // what a linker writes for a place that `b` does not reach
    g.adrp(16, "two");
    g.add_page(16, 16, "two");
    g.label("veneer");
    g.br(16);
    g.label("end");
    g.pointers("functions", {"one", "two"});
    const Found r = analysed(g.program({{"method", "by_number"}, {"by_number", "one"}, {"far", "end"}}));
    CHECK(r.clean());
    CHECK(r.way(g.offset("method"), g.offset("method") + 8) == Way::Jump);
    CHECK(r.way(g.offset("by_number"), g.offset("br")) == Way::Jump);
    CHECK(same(r.targets(g.offset("far"), g.offset("veneer")), places(g, {"two"})));
    CHECK(same(r.starts(), places(g, {"method", "by_number", "one", "two", "far"})));
}
TEST_CASE(what_is_not_found_says_how_to_help) {
    Switch g;
    g.ldr(9, 0);                                                            // the table is wherever the guest says
    g.ldrb_x(8, 9, 1);
    g.adr(10, "c0");
    g.add_lsl(10, 10, 8, 2);
    g.jump(10);
    g.cases(3);
    const uint32_t f = g.offset("f"), br = g.offset("br");
    const Program p = g.program({{"f", "end"}});
    Found r = analysed(p);
    CHECK(r.problem(fmt::format("test_{:X}: {:X}:", f, br)));
    CHECK(r.problem(fmt::format("[[switch]]\nat = 0x{:X}\ntargets = []", br)));
    CHECK_EQ(r.unit.problems.size(), size_t(1));
    CHECK(r.way(f, br) == Way::Jump);
    Options told;
    told.switches[br] = {g.offset("c0"), g.offset("c2")};
    r = analysed(p, told);
    CHECK(r.clean());
    CHECK(r.way(f, br) == Way::Switch);
    CHECK(same(r.targets(f, br), places(g, {"c0", "c2"})));
}
TEST_CASE(a_table_without_an_end) {
    Switch g;
    g.place_of(9, "table");
    g.ldrh_x(8, 9, 1);                                                      // any number
    g.adr(10, "c0");
    g.add_lsl(10, 10, 8, 2);
    g.jump(10);
    g.cases(3);
    g.rodata("table", 2, 2, "c0", names(3));
    const uint32_t f = g.offset("f"), br = g.offset("br");
    const Found r = analysed(g.program({{"f", "end"}}));
    CHECK(r.problem(fmt::format("[[switch]]\nat = 0x{:X}\ntargets = [0x{:X}", br, g.offset("c0"))));
    CHECK(r.way(f, br) == Way::Switch);
    for (const std::string& n : names(3)) CHECK_EQ(r.targets(f, br).count(g.offset(n)), size_t(1));
}
TEST_CASE(options_that_mean_nothing) {
    Switch g;
    g.cases(1);
    Options wrong;
    wrong.switches[g.offset("f")] = {g.offset("c0"), 0x5000000};
    const Found r = analysed(g.program({{"f", "end"}}), wrong);
    CHECK(r.problem("[[switch]]: there is no br at"));
    CHECK(r.problem("there is no code at 5000000"));
}

TEST_MAIN_BEGIN
RUN(bytes_from_a_place_in_the_code);
RUN(halves_from_a_place_in_the_code);
RUN(words_from_the_table);
RUN(a_table_in_the_code);
RUN(signed_bytes);
RUN(signed_halves);
RUN(sign_by_the_load);
RUN(addresses);
RUN(threaded_interpreter);
RUN(the_switch_is_where_the_branch_goes);
RUN(two_conditions_in_one);
RUN(signed_comparisons);
RUN(a_mask);
RUN(a_minimum);
RUN(one_of_two_places);
RUN(the_table_is_known_since_before_the_loop);
RUN(the_index_waits_on_the_stack);
RUN(a_switch_in_a_case_of_another);
RUN(calls_that_end_a_function);
RUN(what_is_not_found_says_how_to_help);
RUN(a_table_without_an_end);
RUN(options_that_mean_nothing);
TEST_MAIN_END
