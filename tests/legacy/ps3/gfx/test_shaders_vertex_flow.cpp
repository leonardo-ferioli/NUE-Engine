// Branches, loops, subroutines, address and condition registers of vertex programs.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {
constexpr Vec4 kOne{1, 1, 1, 1};

// Whether the program came out with SPIR-V's own choices and loops, or as a switch in a loop.
bool has_switch(const TranslatedShader& shader) {
    for (size_t i = 5; i < shader.spirv.size(); i += shader.spirv[i] >> 16) if ((shader.spirv[i] & 0xFFFF) == nue::legacy::spirv::OpSwitch) return true;
    return false;
}
// a < b in the condition register's x, for the attributes 0 and 1.
void compare(VertexProgram& p) {
    p.vec(vp::MOV, R(0), v(0));
    p.vec(vp::SLT, RC("x"), R(0), c(0));
}
}  // namespace

TEST_CASE(a_choice) {
    VertexProgram p;
    compare(p);
    p.vec(vp::MOV, R(1), c(1));
    p.jump(vp::BRI, "end").when(EQ, "x");                                      // round it when a >= 5
    p.vec(vp::MOV, R(1), c(2));
    p.label("end");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    for (const float a : {1.0f, 5.0f, 9.0f}) {
        VertexRun r;
        r.attribute(0, {a, 0, 0, 0});
        r.constant(0, {5, 5, 5, 5});
        r.constant(1, {10, 11, 12, 13});
        r.constant(2, {20, 21, 22, 23});
        CHECK(r.run(p));
        CHECK_EQ(r.tex(0)[1], a < 5 ? 21.0f : 11.0f);
        CHECK(!has_switch(r.shader));
    }
}

TEST_CASE(a_choice_between_two) {
    VertexProgram p;
    compare(p);
    p.jump(vp::BRI, "other").when(EQ, "x");
    p.vec(vp::MOV, R(1), c(1));
    p.jump(vp::BRI, "end");
    p.label("other");
    p.vec(vp::MOV, R(1), c(2));
    p.label("end");
    p.vec(vp::ADD, O(vp::TEX0), R(1), R(0)).end();
    for (const float a : {1.0f, 9.0f}) {
        VertexRun r;
        r.attribute(0, {a, 0, 0, 0});
        r.constant(0, {5, 5, 5, 5});
        r.constant(1, {10, 11, 12, 13});
        r.constant(2, {20, 21, 22, 23});
        CHECK(r.run(p));
        CHECK_EQ(r.tex(0)[0], a < 5 ? 10 + a : 20 + a);
        CHECK(!has_switch(r.shader));
    }
}

// for (;;) { sum += i; if (++i > n) break; if (sum > limit) break; }
TEST_CASE(a_loop_with_a_break) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), c(0));                                                // sum, i: 0
    p.label("again");
    p.vec(vp::ADD, R(1, "x"), R(1), R(1).y());
    p.vec(vp::ADD, R(1, "y"), R(1), c(1));
    p.vec(vp::SGT, RC("x"), R(1).x(), v(1).x());
    p.jump(vp::BRI, "end").when(NE, "x");
    p.vec(vp::SLE, RC("x"), R(1).y(), v(0).x());
    p.jump(vp::BRI, "again").when(NE, "x");
    p.label("end");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    const auto run = [&](float n, float limit) {
        VertexRun r;
        r.attribute(0, {n, n, n, n});
        r.attribute(1, {limit, limit, limit, limit});
        r.constant(1, kOne);
        CHECK(r.run(p));
        CHECK(!has_switch(r.shader));
        return r.tex(0);
    };
    CHECK_VEC(run(4, 1000), {10, 5, 0, 0});
    CHECK_VEC(run(100, 1000), {1035, 46, 0, 0});                               // 0 + 1 + ... + 45
    CHECK_VEC(run(-1, 1000), {0, 1, 0, 0});                                    // the body runs once
}

TEST_CASE(loops_in_loops) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), c(0));
    p.label("outer");
    p.vec(vp::MOV, R(1, "z"), c(0));
    p.label("inner");
    p.vec(vp::ADD, R(1, "xz"), R(1), c(1));
    p.vec(vp::SLT, RC("x"), R(1).z(), v(0).x());
    p.jump(vp::BRI, "inner").when(NE, "x");
    p.vec(vp::ADD, R(1, "y"), R(1), c(1));
    p.vec(vp::SLT, RC("x"), R(1).y(), v(0).x());
    p.jump(vp::BRI, "outer").when(NE, "x");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    VertexRun r;
    r.attribute(0, {7, 7, 7, 7});
    r.constant(1, kOne);
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {49, 7, 7, 0});
    CHECK(!has_switch(r.shader));
}

TEST_CASE(subroutines) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), v(0));
    p.jump(vp::CLI, "twice");
    p.jump(vp::CLI, "more");
    p.jump(vp::CAL, "more").when(LT, "x");                                     // only when R1.x is below 0
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    p.label("twice");
    p.vec(vp::ADD, R(1), R(1), R(1)).cc();
    p.jump(vp::RET).when(LT, "x");
    p.vec(vp::ADD, R(1, "w"), R(1), c(1));
    p.jump(vp::RET);
    p.label("more");
    p.jump(vp::CLI, "one");
    p.jump(vp::CLI, "one");
    p.jump(vp::RET);
    p.label("one");
    p.vec(vp::ADD, R(1, "z"), R(1), c(1));
    p.jump(vp::RET);
    for (const float x : {3.0f, -3.0f}) {
        VertexRun r;
        r.attribute(0, {x, 1, 1, 1});
        r.constant(1, kOne);
        CHECK(r.run(p));
        CHECK(!has_switch(r.shader));
        if (x > 0) CHECK_VEC(r.tex(0), {6, 2, 4, 3});
        else CHECK_VEC(r.tex(0), {-6, 2, 6, 2});
    }
}

TEST_CASE(branches_on_booleans) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), c(0));
    p.jump(vp::BRB, "next").boolean(5, true);
    p.vec(vp::ADD, R(1, "x"), R(1), c(1));
    p.label("next");
    p.jump(vp::BRB, "end").boolean(9, false);
    p.vec(vp::ADD, R(1, "y"), R(1), c(1));
    p.label("end");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    for (const uint32_t bits : {0u, 1u << 5, 1u << 9, 1u << 5 | 1u << 9}) {
        VertexRun r;
        r.uniforms.branch_bits = bits;
        r.constant(1, kOne);
        CHECK(r.run(p));
        CHECK_EQ(r.tex(0)[0], bits & 1u << 5 ? 0.0f : 1.0f);
        CHECK_EQ(r.tex(0)[1], bits & 1u << 9 ? 1.0f : 0.0f);
    }
}

// A branch from one loop into the middle of a choice: SPIR-V has nothing like it.
TEST_CASE(tangled_branches) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), c(0));
    p.vec(vp::SLT, RC("x"), v(0), c(1));
    p.jump(vp::BRI, "middle").when(NE, "x");                                   // into the loop
    p.label("again");
    p.vec(vp::ADD, R(1, "x"), R(1), c(1));
    p.label("middle");
    p.vec(vp::ADD, R(1, "y"), R(1), c(1));
    p.vec(vp::SLT, RC("x"), R(1).y(), c(2));
    p.jump(vp::BRI, "again").when(NE, "x");
    p.jump(vp::CLI, "sub");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    p.label("sub");
    p.vec(vp::ADD, R(1, "z"), R(1), c(1));
    p.jump(vp::RET);
    for (const float x : {0.0f, 1.0f}) {
        VertexRun r;
        r.attribute(0, {x, 0, 0, 0});
        r.constant(1, kOne);
        r.constant(2, {4, 4, 4, 4});
        CHECK(r.run(p));
        CHECK(has_switch(r.shader));
        CHECK_VEC_OF("tangled", r.tex(0), (Vec4{x < 1 ? 3.0f : 4.0f, 4, 1, 0}));
    }
}

TEST_CASE(a_routine_that_calls_itself) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), c(0));
    p.jump(vp::CLI, "down");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    p.label("down");
    p.vec(vp::ADD, R(1, "x"), R(1), c(1));
    p.vec(vp::SLT, RC("x"), R(1), c(2));
    p.jump(vp::CLI, "down").when(NE, "x");
    p.vec(vp::ADD, R(1, "y"), R(1), c(1));                                     // once for each of them, on the way back
    p.jump(vp::RET);
    VertexRun r;
    r.constant(1, kOne);
    r.constant(2, {5, 5, 5, 5});
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {5, 5, 0, 0});
}

TEST_CASE(a_branch_by_address) {
    VertexProgram p;
    p.vec(vp::ARL, A(1, "y"), v(0));
    p.jump(vp::BRA).address(1, 'y');
    for (uint32_t i = 0; i < 3; ++i) {
        p.vec(vp::MOV, R(1), c(i));
        p.jump(vp::BRI, "end");
    }
    p.label("end");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    for (uint32_t i = 0; i < 3; ++i) {
        VertexRun r;
        r.attribute(0, {0, 2.5f + 2 * float(i), 0, 0});
        for (uint32_t n = 0; n < 3; ++n) r.constant(n, {float(n), 1, 2, 3});
        CHECK(r.run(p));
        CHECK_EQ(r.tex(0)[0], float(i));
    }
}

// The operation beside a branch is carried out either way, and the branch looks at the condition from before it.
TEST_CASE(an_operation_beside_a_branch) {
    VertexProgram p;
    compare(p);
    p.vec(vp::MOV, R(1), c(1)).cc();                                           // sets the condition register too: all 1
    p.vec(vp::MOV, R(1, "x"), c(0)).cc().branch(vp::BRI, "end").when(NE, "x");
    p.vec(vp::ADD, R(1, "y"), R(1), c(1));
    p.label("end");
    p.vec(vp::MOV, O(vp::TEX0), R(1)).end();
    VertexRun r;
    r.constant(1, kOne);
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {0, 1, 1, 1});
}

TEST_CASE(conditional_writes) {
    VertexProgram p;
    p.vec(vp::MOV, R(1), v(0)).cc(1);                                          // the second condition register
    p.vec(vp::MOV, R(2), c(2));
    p.vec(vp::MOV, R(2, "xyz"), c(1)).when(LT, "xyzw", 1);
    p.vec(vp::MOV, O(vp::TEX0), R(2));
    p.vec(vp::MOV, R(3), c(2));
    p.vec(vp::MOV, R(3), c(1)).when(GE, "wzyx", 1);
    p.vec(vp::MOV, O(vp::TEX0 + 1), R(3));
    p.vec(vp::MOV, R(4), c(2));
    p.vec(vp::MOV, R(4), c(1)).when(FL, "xyzw", 1);
    p.vec(vp::MOV, O(vp::TEX0 + 2), R(4)).end();
    VertexRun r;
    r.attribute(0, {-1, 0, 1, -2});
    r.constant(1, kOne);
    r.constant(2, {5, 6, 7, 8});
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {1, 6, 7, 8});
    CHECK_VEC(r.tex(1), {5, 1, 1, 8});
    CHECK_VEC(r.tex(2), {5, 6, 7, 8});
}

TEST_CASE(address_registers) {
    VertexProgram p;
    p.vec(vp::ARL, A(0), v(0));                                                // 2, -3, 1, 470
    p.vec(vp::ARR, A(1), v(1));                                                // 3, 2, 600, -1
    p.vec(vp::MOV, O(vp::TEX0, "x"), c(10).by(0, 'x'));
    p.vec(vp::MOV, O(vp::TEX0, "y"), c(10).by(0, 'y'));
    p.vec(vp::MOV, O(vp::TEX0, "z"), c(10).by(1, 'x'));
    p.vec(vp::MOV, O(vp::TEX0, "w"), c(0).by(0, 'w'));                         // behind the last constant
    p.vec(vp::MOV, O(vp::TEX0 + 1, "x"), c(0).by(1, 'z'));                     // 600 is 88 of 512
    p.vec(vp::MOV, O(vp::TEX0 + 1, "y"), v(3).by(1, 'w'));                     // v2
    p.vec(vp::ARA, A(1)).address(0);                                           // 2 + 1, -3 + 470
    p.vec(vp::MOV, O(vp::TEX0 + 1, "z"), c(0).by(1, 'x'));
    p.vec(vp::MOV, O(vp::TEX0 + 1, "w"), c(0).by(1, 'y')).end();
    VertexRun r;
    r.attribute(0, {2.9f, -2.1f, 1, 470.5f});
    r.attribute(1, {2.9f, 2.1f, 600, -0.9f});
    r.attribute(2, {77, 78, 79, 80});
    for (uint32_t i = 0; i < 468; ++i) r.constant(i, {float(i), float(i), float(i), float(i)});
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {12, 7, 13, 0});
    CHECK_VEC(r.tex(1), {88, 78, 3, 467});
}

TEST_CASE(the_address_stack) {
    VertexProgram p;
    p.vec(vp::ARL, A(0), v(0));
    p.sca(vp::PSH, RC()).address(0);
    p.vec(vp::ARL, A(0), v(1));
    p.sca(vp::PSH, RC()).address(0);
    p.vec(vp::ARL, A(0), v(2));
    p.vec(vp::MOV, O(vp::TEX0, "x"), c(0).by(0, 'x'));
    p.sca(vp::POP, RC()).address(0);
    p.vec(vp::MOV, O(vp::TEX0, "y"), c(0).by(0, 'x'));
    p.sca(vp::POP, RC()).address(0);
    p.vec(vp::MOV, O(vp::TEX0, "z"), c(0).by(0, 'x')).end();
    VertexRun r;
    for (uint32_t i = 0; i < 3; ++i) r.attribute(i, {float(i + 4), 0, 0, 0});
    for (uint32_t i = 0; i < 468; ++i) r.constant(i, {float(i), float(i), float(i), float(i)});
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {6, 5, 4, 1});
}

TEST_CASE(branches_to_nowhere) {
    VertexKey key;
    VertexProgram p;
    p.jump(vp::BRI, "end").when(NE);
    p.vec(vp::MOV, R(0), v(0)).end();
    p.label("end");
    p.vec(vp::MOV, R(0), v(0)).end();
    key.program = p.words();
    key.program.pop_back();
    CHECK_STR(translate_vertex(key).error.c_str(), "vertex program: slot 0 leads to slot 2, which the program does not have");
    CHECK_STR(translate_vertex(VertexKey()).error.c_str(), "vertex program: the program does not have its first slot, 0");
}

TEST_MAIN_BEGIN
RUN(a_choice);
RUN(a_choice_between_two);
RUN(a_loop_with_a_break);
RUN(loops_in_loops);
RUN(subroutines);
RUN(branches_on_booleans);
RUN(tangled_branches);
RUN(a_routine_that_calls_itself);
RUN(a_branch_by_address);
RUN(an_operation_beside_a_branch);
RUN(conditional_writes);
RUN(address_registers);
RUN(the_address_stack);
RUN(branches_to_nowhere);
TEST_MAIN_END
