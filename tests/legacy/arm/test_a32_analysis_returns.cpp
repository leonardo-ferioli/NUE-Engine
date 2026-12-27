// The analysis of functions that do not come back the way they were called: a32/returns/code.hpp, and what the options landings, landing_points and no_return do.
#include "a32/returns/code.hpp"
#include "a32/switches/analysis.hpp"

using namespace analysis_test;

static void guest(Isa isa) {
    const returns_test::Returns r = returns_test::returns(isa);
    const auto key = [&](const char* name) { return r.at.at(name); };
    const Found f = analysed(r.program);
    CHECK(f.clean());
    CHECK(f.analysis.returns_twice.count(key("save")) && f.analysis.returns_twice.count(key("t_save")) && f.analysis.returns_twice.count(key("turn")));
    CHECK(!f.analysis.returns_twice.count(key("jump")) && !f.analysis.returns_twice.count(key("deep")) && !f.analysis.returns_twice.count(key("tries")));
    CHECK(f.landings(key("tries")) == std::vector<uint32_t>{key("saved")});
    CHECK(f.landings(key("t_tries")) == std::vector<uint32_t>{key("t_saved")});
    CHECK_EQ(f.landings(key("here")).size(), size_t(3));
    CHECK_EQ(f.landings(key("there")).size(), size_t(1));               // nothing calls it: its address was made from pc and stored
    CHECK(f.landings(key("outer")).empty() && f.landings(key("deep")).empty());
    CHECK(f.at(key("jump")) && !f.at(key("jump"))->returns);            // by its shape
    CHECK(f.at(key("save"))->returns && f.at(key("turn"))->returns && f.at(key("deep"))->returns && f.at(key("inner"))->returns);
    CHECK(f.landings(key("long_loop")) == std::vector<uint32_t>{key("loop_middle")});
    CHECK_EQ(f.at(key("with_ten"))->code.size(), size_t(2));
    CHECK_EQ(f.at(key("add_three"))->code.size(), size_t(1));
}
TEST_CASE(the_guest_v4t) { guest(Isa::V4T); }
TEST_CASE(the_guest_v5te) { guest(Isa::V5TE); }

TEST_CASE(which_landings) {
    const returns_test::Returns r = returns_test::returns(Isa::V4T);
    Options o;
    o.landings = Landings::None;
    CHECK(analysed(r.program, o).landings(r.at.at("tries")).empty());
    o.landings = Landings::All;
    const Found all = analysed(r.program, o);
    CHECK_EQ(all.landings(r.at.at("tries")).size(), size_t(2));         // both calls
    CHECK_EQ(all.landings(r.at.at("outer")).size(), size_t(1));

    A32Asm a(kBase);
    a.svc(5);
    a.bx(14);
    CHECK(analysed(a, Isa::V4T, {kBase}, o).landings(kBase) == std::vector<uint32_t>{kBase + 4});
}

// The save of a Nintendo DS thread stores where it goes on in itself: that place is behind its return, and nothing else leads there.
TEST_CASE(a_place_in_itself) {
    A32Asm a(kBase);
    a.label("save");
    a.stm(0, 0x7FFF);                                                   // r0 to lr
    a.add(1, 15, imm(8));                                               // 04: + 8 + 8 = 14
    a.str(1, 0, 60);
    a.mov(0, imm(0));
    a.bx(14);
    a.label("again");
    a.mov(0, imm(1));
    a.bx(14);
    a.label("caller");
    a.push(0x4000);
    a.bl("save");
    a.label("back");
    a.pop(0x4000);
    a.bx(14);
    const Found f = analysed(a, Isa::V5TE, {a.address("caller")});
    CHECK(f.clean());
    CHECK(f.landings(kBase) == std::vector<uint32_t>{a.address("again")});
    CHECK(f.has(kBase, a.address("again") + 4));
    CHECK(f.landings(a.address("caller")) == std::vector<uint32_t>{a.address("back")});
}

// Behind a call that nobody comes back from there may be anything. The function that never returns is found by its shape, along with those that end in it.
TEST_CASE(no_return) {
    A32Asm a(kBase);
    a.push(0x4000);
    a.bl("fails");
    a.word(0xFFFFFFFF);
    a.label("fails");
    a.mov(0, imm(1));
    a.bl("stops");
    a.word(0xFFFFFFFF);
    a.label("stops");
    a.b("stops");
    const Found f = analysed(a, Isa::V4T, {kBase});
    CHECK(f.clean());
    CHECK(!f.at(kBase)->returns && !f.at(a.address("fails"))->returns && !f.at(a.address("stops"))->returns);
    CHECK_EQ(f.at(kBase)->code.size(), size_t(2));

    A32Asm b(kBase);                                                    // one that is not in the program: the options have to say it
    b.push(0x4000);
    b.bl("exit");
    b.word(0xFFFFFFFF);
    while (b.here() < kBase + 0x100) b.word(0xFFFFFFFF);
    b.label("exit");
    Program p = program(b, Isa::V4T);
    Options o;
    o.entries = {kBase};
    CHECK(!analysed(p, o).unit.problems.empty());
    o.no_return = {kBase + 0x100};
    CHECK(analysed(p, o).clean());

    A32Asm c(kBase);                                                    // literals behind a call say it too
    c.push(0x4000);
    c.ldr_lit(0, "literal");
    c.bl("exit");
    c.label("literal");
    c.word(0x12345678);
    c.bx(14);
    c.label("exit");
    c.ldr(15, 1);
    const Found g = analysed(c, Isa::V4T, {kBase});
    CHECK(g.clean());
    CHECK_EQ(g.at(kBase)->code.size(), size_t(3));
}

// Thumb: the callee drops the frame of its caller on one way out and returns on the other. It is a function, whatever bl means elsewhere.
TEST_CASE(a_popped_frame_in_thumb) {
    A32Asm a(kBase);
    a.t_push(0x10, true);
    a.t_bl("inner");
    a.t_pop(0x10, false);
    a.t_pop(0x08, false);
    a.t_bx(3);
    a.align(4);
    a.label("inner");
    a.t_cmp(0, 10);
    a.t_b("leaves", GE);
    a.t_bx(14);
    a.label("leaves");
    a.t_pop(0x10, false);
    a.t_pop(0x08, false);
    a.t_bx(3);
    const Found f = analysed(a, Isa::V4T, {kBase + 1});
    CHECK(f.clean());
    CHECK(f.at(a.address("inner") + 1) != nullptr);
    CHECK(f.way(kBase + 1, kBase + 2) == Way::Call);
    CHECK(f.way(a.address("inner") + 1, a.address("leaves") + 4) == Way::Return);
}

// A place that only the person knows: it becomes a part of the function before it, and a row of the table.
TEST_CASE(landing_points) {
    A32Asm a(kBase);
    a.mov(0, imm(1));
    a.bx(14);
    a.label("hidden");
    a.mov(0, imm(2));
    a.bx(14);
    Options o;
    o.landing_points = {a.address("hidden"), kBase + 4};
    const Found f = analysed(a, Isa::V4T, {kBase}, o);
    CHECK(f.clean());
    CHECK_EQ(f.at(kBase)->code.size(), size_t(4));
    CHECK(f.landings(kBase) == (std::vector<uint32_t>{kBase + 4, a.address("hidden")}));
}

TEST_MAIN_BEGIN
    RUN(the_guest_v4t);
    RUN(the_guest_v5te);
    RUN(which_landings);
    RUN(a_place_in_itself);
    RUN(no_return);
    RUN(a_popped_frame_in_thumb);
    RUN(landing_points);
TEST_MAIN_END
