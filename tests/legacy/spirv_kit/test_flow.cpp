// Ways through a shader: choices, loops, calls, and pixels that end before the others.
#include "kit.hpp"

using namespace kit;

// What a module returns at location 0 for an int at location 0.
static uint32_t answer(const Words& module, int32_t n) {
    Invocation io;
    io.inputs[0] = words(n);
    return run(module, io) ? io.outputs[0][0] : 0xdeadbeef;
}

// for (i = 0, sum = 0; i < n; ++i) { if (i == 3) continue; sum += i; if (sum > 100) break; }
static Words summing_loop() {
    Shader s;
    const Id i32 = s.t_int(), b = s.t_bool(), n = s.input(0, i32, true), i = s.local(i32, s.i32(0)), sum = s.local(i32, s.i32(0));
    const Id header = s.new_id(), body = s.new_id(), rest = s.new_id(), onward = s.new_id(), after = s.new_id();
    s.go(header);
    s.begin(header);
    s.loop(s.op_id(OpSLessThan, b, {s.load(i32, i), n}), body, after, after, onward);
    s.begin(body);
    s.choose(s.op_id(OpIEqual, b, {s.load(i32, i), s.i32(3)}), onward, rest);
    s.begin(rest);
    const Id more = s.op_id(OpIAdd, i32, {s.load(i32, sum), s.load(i32, i)});
    s.op(OpStore, {sum, more});
    s.choose(s.op_id(OpSGreaterThan, b, {more, s.i32(100)}), after, onward);
    s.begin(onward);
    s.op(OpStore, {i, s.op_id(OpIAdd, i32, {s.load(i32, i), s.i32(1)})});
    s.go(header);
    s.begin(after);
    s.give(0, s.load(i32, sum), I(0));
    return s.done();
}

TEST_CASE(a_loop_with_a_break) {
    const Words module = summing_loop();
    CHECK_EQ(answer(module, 0), 0u);
    CHECK_EQ(answer(module, 5), 7u);                           // 0 + 1 + 2 + 4
    CHECK_EQ(answer(module, 1000), 102u);                      // the first sum above 100
}

TEST_CASE(a_loop_without_an_end) {
    Invocation io;
    io.inputs[0] = words(1000);
    io.step_limit = 200;
    CHECK(has(failure(summing_loop(), io), "more than 200 instructions: a loop without an end"));
}

// Two values that change places in each turn: each OpPhi reads what the other one was.
TEST_CASE(phis_change_places) {
    Shader s;
    const Id i32 = s.t_int(), n = s.input(0, i32, true);
    const Id before = s.new_id(), header = s.new_id(), onward = s.new_id(), after = s.new_id(), a = s.new_id(), b = s.new_id(), i = s.new_id(), next = s.new_id();
    s.go(before);
    s.begin(before);
    s.go(header);
    s.begin(header);
    s.op(OpPhi, {i32, a, s.i32(1), before, b, onward});
    s.op(OpPhi, {i32, b, s.i32(2), before, a, onward});
    s.op(OpPhi, {i32, i, s.i32(0), before, next, onward});
    s.loop(s.op_id(OpSLessThan, s.t_bool(), {i, n}), onward, after, after, onward);
    s.begin(onward);
    s.op(OpIAdd, {i32, next, i, s.i32(1)});
    s.go(header);
    s.begin(after);
    s.give(0, s.op_id(OpIAdd, i32, {s.op_id(OpIMul, i32, {a, s.i32(10)}), b}), I(0));
    const Words module = s.done();
    CHECK_EQ(answer(module, 0), 12u);
    CHECK_EQ(answer(module, 1), 21u);
    CHECK_EQ(answer(module, 4), 12u);
}

TEST_CASE(a_switch) {
    // x = 0; switch (n) { case 1: x = 10; break; case 2: x += 1; case -3: x += 2; break; default: x = 99; }
    Shader s;
    const Id i32 = s.t_int(), n = s.input(0, i32, true), x = s.local(i32, s.i32(0));
    const Id one = s.new_id(), two = s.new_id(), three = s.new_id(), others = s.new_id(), after = s.new_id();
    const auto add = [&](int32_t v) { s.op(OpStore, {x, s.op_id(OpIAdd, i32, {s.load(i32, x), s.i32(v)})}); };
    s.op(OpSelectionMerge, {after, 0});
    s.op(OpSwitch, {n, others, 1, one, 2, two, uint32_t(-3), three});
    s.begin(one);
    s.op(OpStore, {x, s.i32(10)});
    s.go(after);
    s.begin(two);
    add(1);
    s.go(three);
    s.begin(three);
    add(2);
    s.go(after);
    s.begin(others);
    s.op(OpStore, {x, s.i32(99)});
    s.go(after);
    s.begin(after);
    s.give(0, s.load(i32, x), I(0));
    const Words module = s.done();
    CHECK_EQ(answer(module, 1), 10u);
    CHECK_EQ(answer(module, 2), 3u);
    CHECK_EQ(answer(module, -3), 2u);
    CHECK_EQ(answer(module, 0), 99u);
}

// A switch inside a loop, one of whose cases leaves the loop and another goes on with the next turn.
TEST_CASE(a_switch_in_a_loop) {
    Shader s;
    const Id i32 = s.t_int(), b = s.t_bool(), n = s.input(0, i32, true), i = s.local(i32, s.i32(0)), x = s.local(i32, s.i32(0));
    const Id header = s.new_id(), body = s.new_id(), stop = s.new_id(), skip = s.new_id(), usual = s.new_id(), joined = s.new_id(), onward = s.new_id(), after = s.new_id();
    const auto add = [&](Id place, int32_t v) { s.op(OpStore, {place, s.op_id(OpIAdd, i32, {s.load(i32, place), s.i32(v)})}); };
    s.go(header);
    s.begin(header);
    s.loop(s.op_id(OpSLessThan, b, {s.load(i32, i), n}), body, after, after, onward);
    s.begin(body);
    const Id turn = s.load(i32, i);
    s.op(OpSelectionMerge, {joined, 0});
    s.op(OpSwitch, {turn, usual, 1, skip, 4, stop});
    s.begin(stop);
    s.go(after);
    s.begin(skip);
    s.go(onward);
    s.begin(usual);
    add(x, 1);
    s.go(joined);
    s.begin(joined);
    add(x, 10);
    s.go(onward);
    s.begin(onward);
    add(i, 1);
    s.go(header);
    s.begin(after);
    s.give(0, s.load(i32, x), I(0));
    const Words module = s.done();
    CHECK_EQ(answer(module, 1), 11u);
    CHECK_EQ(answer(module, 3), 22u);                          // the second turn adds nothing
    CHECK_EQ(answer(module, 100), 33u);                        // the fifth is the last
}

// float half_of(float x) { return x * 0.5; }  void both(float x, out float to) { float r = half_of(x); if (x < 0) { to = 0; return; } to = r + half_of(r); }
TEST_CASE(functions) {
    Shader s;
    const Id f = s.t_float(), none = s.t_void(), pointer = s.t_ptr(Function, f), x = s.input(0, f);
    const Id half_of = s.new_id(), both = s.new_id();
    const auto put = [&](uint32_t op, const Words& operands) { Module::put(s.functions, op, operands); };
    const Id a = s.new_id(), product = s.new_id(), first = s.new_id();
    put(OpFunction, {f, half_of, 0, s.type(OpTypeFunction, {f, f})});
    put(OpFunctionParameter, {f, a});
    put(OpLabel, {first});
    put(OpFMul, {f, product, a, s.f32(0.5f)});
    put(OpReturnValue, {product});
    put(OpFunctionEnd, {});
    const Id c = s.new_id(), to = s.new_id(), begin = s.new_id(), below = s.new_id(), above = s.new_id(), local = s.new_id(), r = s.new_id(), less = s.new_id(), kept = s.new_id(),
        q = s.new_id(), sum = s.new_id();
    put(OpFunction, {none, both, 0, s.type(OpTypeFunction, {none, f, pointer})});
    put(OpFunctionParameter, {f, c});
    put(OpFunctionParameter, {pointer, to});
    put(OpLabel, {begin});
    put(OpVariable, {pointer, local, Function});
    put(OpFunctionCall, {f, r, half_of, c});
    put(OpStore, {local, r});
    put(OpFOrdLessThan, {s.t_bool(), less, c, s.f32(0)});
    put(OpSelectionMerge, {above, 0});
    put(OpBranchConditional, {less, below, above});
    put(OpLabel, {below});
    put(OpStore, {to, s.f32(0)});
    put(OpReturn, {});
    put(OpLabel, {above});
    put(OpLoad, {f, kept, local});
    put(OpFunctionCall, {f, q, half_of, kept});
    put(OpFAdd, {f, sum, kept, q});
    put(OpStore, {to, sum});
    put(OpReturn, {});
    put(OpFunctionEnd, {});
    const Id place = s.local(f), other = s.local(f);
    s.op_id(OpFunctionCall, none, {both, x, place});
    s.op_id(OpFunctionCall, none, {both, s.f32(-8), other});
    s.give(0, s.load(f, place), F(0));
    s.give(1, s.load(f, other), F(0));
    Invocation io;
    io.inputs[0] = floats(16);
    CHECK(run(s.done(), io) && same(F(12), io.outputs[0], "x / 2 + x / 4") && same(F(0), io.outputs[1], "of a negative number"));
}

// A pixel that is thrown away ends there; what it wrote before still comes out.
TEST_CASE(discard) {
    for (const uint32_t end : {uint32_t(OpKill), uint32_t(OpTerminateInvocation)}) {
        Shader s;
        if (end == OpTerminateInvocation) s.extension("SPV_KHR_terminate_invocation");
        const Id f = s.t_float(), x = s.input(0, f), out = s.output(0, f), gone = s.new_id(), after = s.new_id();
        s.op(OpStore, {out, s.f32(1)});
        s.choose(s.op_id(OpFOrdLessThan, s.t_bool(), {x, s.f32(0.5f)}), gone, after, after);
        s.begin(gone);
        s.op(end, {});
        s.begin(after);
        s.op(OpStore, {out, s.f32(2)});
        const Words module = s.done();
        Invocation io;
        io.inputs[0] = floats(0.75f);
        CHECK(run(module, io) && !io.discarded && same(F(2), io.outputs[0], "a pixel that stays"));
        io.inputs[0] = floats(0.25f);                                          // the same invocation again: the answers of the last run are gone
        CHECK(run(module, io) && io.discarded && same(F(1), io.outputs[0], "a pixel that goes"));
    }
}

// A demoted pixel goes on, for the sake of its neighbours, and leaves no trace in memory.
TEST_CASE(demotion) {
    Shader s;
    s.capability(CapDemoteToHelperInvocation);
    s.extension("SPV_EXT_demote_to_helper_invocation");
    const Id u = s.t_uint(), b = s.t_bool(), array = s.own_type(OpTypeArray, {u, s.u32(2)}), block = s.own_type(OpTypeStruct, {array});
    s.decorate(array, {DecArrayStride, 4});
    s.decorate(block, {DecBufferBlock});
    s.decorate_member(block, 0, {DecOffset, 0});
    const Id buffer = s.buffer(Uniform, block, 0);
    const auto store = [&](uint32_t i, uint32_t v) { s.op(OpStore, {s.at(Uniform, u, buffer, {s.u32(0), s.u32(i)}), s.u32(v)}); };
    s.give(0, s.op_id(OpIsHelperInvocation, b, {}), B(0));
    store(0, 7);
    s.op(OpDemoteToHelperInvocation, {});
    store(1, 8);
    s.give(1, s.op_id(OpIsHelperInvocation, b, {}), B(0));
    Invocation io;
    io.buffers[0].resize(8);
    CHECK(run(s.done(), io));
    CHECK(io.discarded);
    CHECK_EQ(io.outputs[0][0], 0u);
    CHECK_EQ(io.outputs[1][0], 1u);
    CHECK_EQ(int(io.buffers[0][0]), 7);
    CHECK_EQ(int(io.buffers[0][4]), 0);
}

TEST_CASE(a_place_that_is_not_to_be_reached) {
    Shader s;
    const Id b = s.t_bool(), n = s.input(0, s.t_int(), true), bad = s.new_id(), after = s.new_id();
    s.choose(s.op_id(OpIEqual, b, {n, s.i32(0)}), bad, after, after);
    s.begin(bad);
    s.op(OpUnreachable, {});
    s.begin(after);
    s.give(0, s.i32(5), I(0));
    const Words module = s.done();
    CHECK_EQ(answer(module, 1), 5u);
    Invocation io;
    CHECK(has(failure(module, io), "OpUnreachable: is reached"));
}

TEST_CASE(without_a_module) {
    Evaluator e;
    Invocation io;
    std::string error;
    CHECK(!e.run(io, &error) && has(error, "no module is loaded"));
    CHECK(!e.load(Words{1, 2, 3}, &error) && !e.run(io, &error) && has(error, "no module is loaded"));
    CHECK(e.load(summing_loop(), &error) && error.empty() && e.run(io, &error) && error.empty());
    CHECK(!e.load(Words{1, 2, 3}) && !e.run(io));             // nobody has to ask why
}

TEST_MAIN_BEGIN
RUN(a_loop_with_a_break);
RUN(a_loop_without_an_end);
RUN(phis_change_places);
RUN(a_switch);
RUN(a_switch_in_a_loop);
RUN(functions);
RUN(discard);
RUN(demotion);
RUN(a_place_that_is_not_to_be_reached);
RUN(without_a_module);
TEST_MAIN_END
