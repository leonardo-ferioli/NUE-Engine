// What goes into a shader and comes out of it: locations and their components, and the variables that are built in.
#include "kit.hpp"

using namespace kit;

TEST_CASE(components) {
    // layout(location = 0) out vec2 a; layout(location = 0, component = 3) out float b; layout(location = 0, index = 1) out vec4 c; layout(location = 2) out vec4 d;
    Shader s;
    const Id f = s.t_float(), v2 = s.t_vec(f, 2), v4 = s.t_vec(f, 4);
    const Id a = s.output(0, v2), b = s.output(0, f), c = s.output(0, v4), d = s.output(2, v4), x = s.input(4, f);
    s.decorate(b, {DecComponent, 3});
    s.decorate(c, {DecIndex, 1});
    s.op(OpStore, {a, s.make(F(1, 2))});
    s.op(OpStore, {b, x});
    s.op(OpStore, {c, s.make(F(5, 6, 7, 8))});
    s.op(OpStore, {s.at(Output, f, d, {s.u32(2)}), s.f32(9)});          // one component of four
    Invocation io;
    io.inputs[4] = floats(4);
    CHECK(run(s.done(), io));
    CHECK(same(F(1, 2, 0, 4), io.outputs[0], "location 0") && same(F(5, 6, 7, 8), io.second_outputs[0], "its second colour") && same(F(0, 0, 9, 0), io.outputs[2], "location 2"));
    CHECK_EQ(io.written[0], 0xbu);
    CHECK_EQ(io.written[2], 4u);
    CHECK(io.outputs.size() == 2 && io.second_outputs.size() == 1);
}

TEST_CASE(inputs) {
    Shader s;
    const Id f = s.t_float(), v2 = s.t_vec(f, 2), m = s.t_mat(s.t_vec(f, 3), 2), pair = s.t_array(v2, 2);
    const Id part = s.global(Input, f);                                 // the last component of location 0, whose first two are another input
    s.decorate(part, {DecLocation, 0});
    s.decorate(part, {DecComponent, 3});
    const Id first = s.input(0, v2), matrix = s.input(1, m), array = s.input(3, pair), whole = s.input(9, s.t_vec(s.t_uint(), 2), true), missing = s.input(10, f);
    s.give(0, s.op_id(OpCompositeConstruct, s.t_vec(f, 3), {first, s.load(f, part)}), F(0, 0, 0));
    s.give(1, s.op_id(OpCompositeExtract, s.t_vec(f, 3), {matrix, 1}), F(0, 0, 0));      // a matrix takes a location for each column
    s.give(2, s.op_id(OpCompositeExtract, v2, {array, 1}), F(0, 0));
    s.give(3, whole, U(0, 0));
    s.give(4, missing, F(0));
    Invocation io;
    io.inputs[0] = floats(1, 2, 3, 4);
    io.inputs[1] = floats(10, 11, 12);
    io.inputs[2] = floats(20, 21, 22);
    io.inputs[3] = floats(30, 31);
    io.inputs[4] = floats(40, 41);
    io.inputs[9] = words(0xffffffffu, 7);
    CHECK(run(s.done(), io));
    CHECK(same(F(1, 2, 4), io.outputs[0], "location 0") && same(F(20, 21, 22), io.outputs[1], "a column") && same(F(40, 41), io.outputs[2], "an element"));
    CHECK(same(U(0xffffffffu, 7), io.outputs[3], "integers") && same(F(0), io.outputs[4], "an input that nobody gave"));
}

// out gl_PerVertex { vec4 gl_Position; float gl_PointSize; float gl_ClipDistance[2]; };
TEST_CASE(a_vertex) {
    Shader s(kVertex);
    s.capability(CapClipDistance);
    const Id f = s.t_float(), v4 = s.t_vec(f, 4), distances = s.t_array(f, 2), block = s.own_type(OpTypeStruct, {v4, f, distances}), out = s.global(Output, block);
    s.decorate(block, {DecBlock});
    s.decorate_member(block, 0, {DecBuiltIn, BiPosition});
    s.decorate_member(block, 1, {DecBuiltIn, BiPointSize});
    s.decorate_member(block, 2, {DecBuiltIn, BiClipDistance});
    const Id number = s.global(Input, s.t_int());
    s.decorate(number, {DecBuiltIn, BiVertexIndex});
    const Id x = s.op_id(OpConvertSToF, f, {s.load(s.t_int(), number)}), corner = s.global(Output, s.t_vec(f, 2));
    s.decorate(corner, {DecLocation, 0});
    s.op(OpStore, {s.at(Output, v4, out, {s.i32(0)}), s.op_id(OpCompositeConstruct, v4, {x, s.f32(2), s.f32(0), s.f32(1)})});
    s.op(OpStore, {s.at(Output, f, out, {s.i32(1)}), s.f32(16)});
    s.op(OpStore, {s.at(Output, f, out, {s.i32(2), s.i32(1)}), s.f32(-0.5f)});
    s.op(OpStore, {corner, s.op_id(OpCompositeConstruct, s.t_vec(f, 2), {x, x})});
    Invocation io;
    io.builtins[BiVertexIndex] = words(3);
    CHECK(run(s.done(), io));
    CHECK(io.position == (Vec4{3, 2, 0, 1}) && io.point_size == 16 && io.clip_distance == (std::vector<float>{0, -0.5f}));
    CHECK(same(F(3, 3), io.outputs[0], "corner") && io.outputs.size() == 1 && io.builtin_outputs.empty());
}

TEST_CASE(a_pixel) {
    // Depth and the mask of samples, only when the pixel lies in the front.
    Shader s;
    s.execution_mode({12});                                             // DepthReplacing
    const Id f = s.t_float(), b = s.t_bool(), v4 = s.t_vec(f, 4), i32 = s.t_int(), masks = s.t_array(i32, 1);
    const auto builtin = [&](uint32_t storage, Id type, uint32_t which) { const Id v = s.global(storage, type); s.decorate(v, {DecBuiltIn, which}); return v; };
    const Id depth = builtin(Output, f, BiFragDepth), mask = builtin(Output, masks, BiSampleMask), place = builtin(Input, v4, BiFragCoord), front = builtin(Input, b, BiFrontFacing);
    const Id yes = s.new_id(), after = s.new_id();
    s.choose(s.load(b, front), yes, after, after);
    s.begin(yes);
    s.op(OpStore, {depth, s.op_id(OpCompositeExtract, f, {s.load(v4, place), 2})});
    s.op(OpStore, {s.at(Output, i32, mask, {s.i32(0)}), s.i32(5)});
    s.go(after);
    s.begin(after);
    const Words module = s.done();
    Invocation io;
    io.builtins[BiFragCoord] = floats(100.5f, 7.5f, 0.25f, 1);
    CHECK(run(module, io) && io.depth == -1);
    io.builtins[BiFrontFacing] = words(1);
    CHECK(run(module, io) && io.depth == 0.25f && io.builtin_outputs[BiSampleMask][0] == 5 && io.outputs.empty());
}

TEST_CASE(a_compute_shader) {
    Shader s(kCompute);
    const Id u = s.t_uint(), v3 = s.t_vec(u, 3), id = s.global(Input, v3), index = s.global(Input, u), array = s.own_type(OpTypeRuntimeArray, {u}), block = s.own_type(OpTypeStruct, {array});
    s.decorate(id, {DecBuiltIn, BiGlobalInvocationId});
    s.decorate(index, {DecBuiltIn, BiLocalInvocationIndex});
    s.decorate(array, {DecArrayStride, 4});
    s.decorate(block, {DecBufferBlock});
    s.decorate_member(block, 0, {DecOffset, 0});
    const Id buffer = s.buffer(Uniform, block, 0), y = s.op_id(OpCompositeExtract, u, {s.load(v3, id), 1});
    s.op(OpStore, {s.at(Uniform, u, buffer, {s.u32(0), s.load(u, index)}), y});
    const Words module = s.done();
    Invocation io;
    io.buffers[0].resize(16);
    for (uint32_t i = 0; i < 4; ++i) {                                   // the caller goes through a group itself
        io.builtins[BiGlobalInvocationId] = words(1, 10 + i, 3);
        io.builtins[BiLocalInvocationIndex] = words(i);
        CHECK(run(module, io));
    }
    for (uint32_t i = 0; i < 4; ++i) CHECK_EQ(uint32_t(io.buffers[0][4 * i]), 10 + i);
}

TEST_CASE(an_initial_value) {
    Shader s;
    const Id v2 = s.t_vec(s.t_float(), 2), out = s.global(Output, v2, s.make(F(3, 4)));
    s.decorate(out, {DecLocation, 1});
    Invocation io;
    CHECK(run(s.done(), io) && same(F(3, 4), io.outputs[1], "the initial value"));
    CHECK_EQ(io.written[1], 3u);
}

TEST_MAIN_BEGIN
RUN(components);
RUN(inputs);
RUN(a_vertex);
RUN(a_pixel);
RUN(a_compute_shader);
RUN(an_initial_value);
TEST_MAIN_END
