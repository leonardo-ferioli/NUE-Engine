// The helpers of kit.hpp notice what is wrong: without this, every other test of the folder could pass and say nothing.
#include "kit.hpp"

using namespace kit;

TEST_CASE(values_that_differ) {
    CHECK(same(F(1, 2), floats(1, 2), "equal"));
    CHECK(!same(F(1, 2), floats(1, 3), "the second differs"));
    CHECK(!same(F(0), floats(-0.0f), "the sign of zero"));
    CHECK(!same(I(1), words(2), "whole numbers"));
    CHECK(!same(B(1), words(0), "truth"));
    const Bits4 next = words(bits(1) + 2);
    CHECK(same(F(1), next, "two floats away", 2));
    CHECK(!same(F(1), next, "two floats away", 1));
    CHECK(same(F(NAN), words(0xffc00001), "NaN"));
    CHECK(!same(F(NAN), floats(1), "NaN and a number"));
    CHECK(!same(F(1), words(0x7fc00000), "a number and NaN"));
}

TEST_CASE(results_that_differ) {
    CHECK(gives({OpFAdd, 0}, F(3), {F(1), F(2)}));
    CHECK(!gives({OpFAdd, 0}, F(4), {F(1), F(2)}));
    CHECK(gives({OpExtInst, GFloor}, F(1), {F(1.5f)}));
    CHECK(!gives({OpExtInst, GFloor}, F(2), {F(1.5f)}));
    CHECK(!gives({OpShiftLeftLogical, 0}, U(2), {U(1), U(33)}));                 // the right number, but SPIR-V leaves it open
    CHECK(!gives({OpFAdd, 0}, F(3), {F(1), I(2)}));                              // refused
}

TEST_CASE(modules) {
    Shader good, wrong, endless;
    CHECK(refusal(good.done()).empty());
    wrong.op_id(OpFAdd, wrong.t_float(), {wrong.f32(1), wrong.i32(1)});
    CHECK(!refusal(wrong.done()).empty());
    const Id header = endless.new_id(), onward = endless.new_id(), after = endless.new_id();
    const Id yes = endless.make(B(1));
    endless.go(header);
    endless.begin(header); endless.loop(yes, onward, after, after, onward);
    endless.begin(onward); endless.go(header);
    endless.begin(after);
    Invocation io;
    const Words module = endless.done();
    CHECK(!failure(module, io).empty() && !run(module, io));
    CHECK(has("one two", "two") && !has("one two", "three"));
}

TEST_MAIN_BEGIN
RUN(values_that_differ);
RUN(results_that_differ);
RUN(modules);
TEST_MAIN_END
