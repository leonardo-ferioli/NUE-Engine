// Choices, loops and subroutines of fragment programs, and pixels that are dropped.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {
struct Result { Vec4 color{}; bool dropped = false; };
Result with(const FragmentProgram& f, const Vec4& input, const std::function<void(FragmentRun&)>& prepare = {}) {
    FragmentRun r;
    r.tex(0, input);
    if (prepare) prepare(r);
    if (!r.run(f)) return {{kNaN, kNaN, kNaN, kNaN}, false};
    return {r.color(), r.in.discarded};
}
}  // namespace

TEST_CASE(choices) {
    FragmentProgram f;
    f.op(fp::MOV, R(1), f_in(fp::TEX0)).cc();
    f.ife("not x", "end x").when(GT, "x");
    f.op(fp::MOV, R(0), k(1));
    f.ife("not y", "end y").when(GT, "y");                                     // in it another one, without an other part
    f.op(fp::MOV, R(0, "y"), k(2));
    f.label("not y").label("end y");
    f.label("not x");
    f.op(fp::MOV, R(0), k(3));
    f.label("end x");
    f.op(fp::MOV, R(0, "w"), k(4)).end();
    CHECK_VEC(with(f, {1, 1, 0, 0}).color, {1, 2, 1, 4});
    CHECK_VEC(with(f, {1, -1, 0, 0}).color, {1, 1, 1, 4});
    CHECK_VEC(with(f, {-1, 1, 0, 0}).color, {3, 3, 3, 4});
}

TEST_CASE(a_loop_with_a_break) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(0));
    f.loop(10, 0, 1, "after");
    f.op(fp::ADD, R(0, "xy"), R(0), k(1, 3, 0, 0));
    f.op(fp::SGE, RC("x"), R(0).x(), f_in(fp::TEX0).x()).cc();
    f.brk().when(NE, "x");
    f.op(fp::ADD, R(0, "z"), R(0), k(1));
    f.label("after");
    f.op(fp::MOV, R(0, "w"), k(1)).end();
    CHECK_VEC(with(f, {4, 0, 0, 0}).color, {4, 12, 3, 1});
    CHECK_VEC(with(f, {0, 0, 0, 0}).color, {1, 3, 0, 1});
    CHECK_VEC(with(f, {99, 0, 0, 0}).color, {10, 30, 10, 1});                  // all ten times
}

TEST_CASE(repeats) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(0));
    f.rep(3, "outer");
    f.rep(4, "inner");
    f.op(fp::ADD, R(0, "x"), R(0), k(1));
    f.op(fp::SEQ, RC("x"), R(0).x(), k(6)).cc();
    f.brk().when(NE, "x");                                                     // out of the inner one only
    f.label("inner");
    f.op(fp::ADD, R(0, "y"), R(0), k(1));
    f.label("outer");
    f.rep(0, "never");
    f.op(fp::MOV, R(0, "z"), k(1));
    f.label("never");
    f.op(fp::MOV, R(0, "w"), k(1)).end();
    CHECK_VEC(with(f, {}).color, {10, 3, 0, 1});                               // 4 + 2 + 4
}

// The loop's counter chooses the coordinate: with a first value, a step and a displacement in the instruction.
TEST_CASE(coordinates_by_the_loop_counter) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(0));
    f.loop(3, 6, -2, "after");                                                 // 6, 4, 2
    f.op(fp::MAD, R(0), R(0), k(10), f_tex_at(1));                             // 7, 5, 3
    f.label("after");
    f.op(fp::ADD, R(0, "w"), R(0), f_tex_at(9)).end();                         // the counter is back at 0: coordinate 9
    FragmentRun r;
    for (uint32_t i = 0; i < 10; ++i) r.tex(i, {float(i), float(i) + 0.5f, 1, 0.25f * float(i)});
    CHECK(r.run(f));
    CHECK_VEC(r.color(), {753, 808.5f, 111, 175 + 12.5f + 0.75f + 2.25f});

    FragmentProgram g;
    g.op(fp::MOV, R(0), f_tex_at(-1)).end();
    FragmentRun s;
    for (uint32_t i = 0; i < 10; ++i) s.tex(i, {1, 1, 1, 1});
    CHECK(s.run(g));
    CHECK_VEC(s.color(), {0, 0, 0, 0});                                        // there is no coordinate -1
}

TEST_CASE(subroutines) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(0));
    f.op(fp::MOV, R(1), f_in(fp::TEX0)).cc();
    f.cal("add");
    f.cal("add").when(GT, "x");
    f.rep(2, "after");
    f.cal("both");
    f.label("after");
    f.ret();                                                                   // of the program itself: it ends here
    f.label("both");
    f.cal("add");
    f.op(fp::ADD, R(0, "y"), R(0), k(1));
    f.ret();
    f.label("add");
    f.op(fp::ADD, R(0, "x"), R(0), k(1));
    f.ret().when(LT, "y");
    f.op(fp::ADD, R(0, "z"), R(0), k(1));
    f.ret().end();
    CHECK_VEC(with(f, {1, 1, 0, 0}).color, {4, 2, 4, 0});
    CHECK_VEC(with(f, {-1, 1, 0, 0}).color, {3, 2, 3, 0});
    CHECK_VEC(with(f, {1, -1, 0, 0}).color, {4, 2, 0, 0});
}

// The end bit inside a subroutine ends the program, not only the subroutine.
TEST_CASE(an_end_in_a_subroutine) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(1));
    f.op(fp::MOV, R(1), f_in(fp::TEX0)).cc();
    f.cal("sub");
    f.op(fp::MOV, R(0, "x"), k(2));
    f.ret();
    f.label("sub");
    f.op(fp::MOV, R(0, "y"), k(3));
    f.ret().when(LT, "x");
    f.op(fp::MOV, R(0, "z"), k(4)).end();
    CHECK_VEC(with(f, {1, 0, 0, 0}).color, {1, 3, 4, 1});
    CHECK_VEC(with(f, {-1, 0, 0, 0}).color, {2, 3, 1, 1});
}

TEST_CASE(dropped_pixels) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(1));
    f.op(fp::MOV, RC(), f_in(fp::TEX0)).cc();
    f.kil().when(LT, "xyzz").end();
    CHECK(!with(f, {1, 0, 2, -5}).dropped);
    CHECK(with(f, {1, 0, -2, 5}).dropped);
    CHECK(with(f, {-1, 0, 2, 5}).dropped);
    FragmentProgram g;
    g.kil();
    g.op(fp::MOV, R(0), k(1)).end();
    CHECK(with(g, {}).dropped);
    FragmentRun r;
    CHECK(r.run(g));
    CHECK(r.shader.uses_discard);
}

TEST_CASE(what_does_not_nest) {
    const auto error = [](const FragmentProgram& f) {
        FragmentKey key;
        FragmentSource source;
        CHECK(scan_fragment_program(f.bytes(), source, key.program));
        return translate_fragment(key, source).error;
    };
    FragmentProgram a;
    a.brk();
    a.op(fp::MOV, R(0), k(1)).end();
    CHECK_STR(error(a).c_str(), "fragment program: BRK in slot 0 is in no loop");
    FragmentProgram b;
    b.label("self");
    b.op(fp::MOV, R(0), k(1));
    b.cal("self").end();
    CHECK_STR(error(b).c_str(), "fragment program: the subroutine in slot 0 calls itself");
    FragmentProgram c1;
    c1.rep(2, "end");
    c1.ife("other", "far").when(NE);
    c1.op(fp::MOV, R(0), R(1));
    c1.label("other");
    c1.label("end");
    c1.op(fp::MOV, R(0), R(1));
    c1.label("far");
    c1.op(fp::MOV, R(0), R(1)).end();
    CHECK_STR(error(c1).c_str(), "fragment program: IFE in slot 1 goes to slots 3 and 4");
}

TEST_MAIN_BEGIN
RUN(choices);
RUN(a_loop_with_a_break);
RUN(repeats);
RUN(coordinates_by_the_loop_counter);
RUN(subroutines);
RUN(an_end_in_a_subroutine);
RUN(dropped_pixels);
RUN(what_does_not_nest);
TEST_MAIN_END
