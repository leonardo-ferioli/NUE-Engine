// What a module may have besides the code that the other tests run: words for debuggers, decorations that change no result here, every kind of image, and the built-in
// variables of each kind of shader.
#include "kit.hpp"

using namespace kit;

static Words before(Words module, uint32_t op, uint32_t new_op, const Words& operands) {       // puts an instruction in front of the first one of another kind
    Words in;
    Module::put(in, new_op, operands);
    uint32_t at = 5;
    while ((module[at] & 0xffff) != op) at += module[at] >> 16;
    module.insert(module.begin() + at, in.begin(), in.end());
    return module;
}

TEST_CASE(words_for_debuggers) {
    Shader s;
    const Id f = s.t_float(), file = s.new_id(), pair = s.own_type(OpTypeStruct, {f, f});
    s.name(pair, "Pair");
    const Id v = s.local(pair);
    s.op(OpLine, {file, 3, 1});
    s.op(OpNop, {});
    s.op(OpStore, {s.op_id(OpInBoundsAccessChain, s.t_ptr(Function, f), {v, s.u32(1)}), s.f32(5)});
    s.op(OpNoLine, {});
    s.give(0, s.op_id(OpCompositeExtract, f, {s.load(pair, v), 1}), F(0));
    Words member{pair, 1}, file_name{file};
    for (const uint32_t w : Module::text("second")) member.push_back(w);
    for (const uint32_t w : Module::text("shader.glsl")) file_name.push_back(w);
    Words m = before(s.done(), OpName, OpString, file_name);
    m = before(m, OpName, OpSource, {2, 450, file});                            // GLSL 4.50
    m = before(m, OpDecorate, OpMemberName, member);
    constexpr uint32_t kModuleProcessed = 330;                                  // its place is behind the names
    CHECK(has(refusal(before(m, OpName, kModuleProcessed, Module::text("made by hand"))), "OpName: stands too late in the module"));
    m = before(m, OpDecorate, kModuleProcessed, Module::text("made by hand"));
    Invocation io;
    CHECK(run(m, io) && same(F(5), io.outputs[0], "what was stored"));
    CHECK(has(disassemble(m), "OpMemberName %Pair 1 \"second\"") && has(disassemble(m), "OpSource GLSL 450 %") && has(disassemble(m), " = OpString \"shader.glsl\""));
}

TEST_CASE(decorations_without_effect) {
    Shader s;
    s.capability(CapSampleRateShading);
    const Id f = s.t_float();
    Id sum = s.f32(0);
    uint32_t location = 0;
    for (const Words& d : {Words{DecRelaxedPrecision}, Words{DecNoPerspective}, Words{DecCentroid}, Words{DecSample}}) {
        const Id v = s.global(Input, f);
        s.decorate(v, {DecLocation, location++});
        s.decorate(v, d);
        sum = s.op_id(OpFAdd, f, {sum, s.load(f, v)});
        s.decorate(sum, {DecNoContraction});
    }
    s.give(0, sum, F(0));
    Invocation io;
    for (uint32_t i = 0; i < 4; ++i) io.inputs[i] = floats(1 << i);
    CHECK(run(s.done(), io) && same(F(15), io.outputs[0], "the sum"));
}

TEST_CASE(what_may_not_be_written) {
    for (const bool member : {false, true}) {                                    // the whole buffer, or one member of it
        Shader s;
        s.extension("SPV_KHR_storage_buffer_storage_class");
        const Id u = s.t_uint(), block = s.own_type(OpTypeStruct, {u, u}), v = s.buffer(StorageBuffer, block, 0);
        s.decorate(block, {DecBlock});
        for (uint32_t i = 0; i < 2; ++i) s.decorate_member(block, i, {DecOffset, 4 * i});
        if (member) s.decorate_member(block, 1, {DecNonWritable});
        s.op(OpStore, {s.at(StorageBuffer, u, v, {s.u32(0)}), s.u32(1)});
        CHECK(refusal(Shader(s).done()).empty());
        if (member) s.op(OpStore, {s.at(StorageBuffer, u, v, {s.u32(1)}), s.u32(1)});
        else s.decorate(v, {DecNonWritable});
        CHECK(has(refusal(s.done()), "which can only be read"));
    }
}

TEST_CASE(every_kind_of_image) {
    static constexpr struct { uint32_t dimension, arrayed, capability, numbers; } kCases[] = {      // numbers: of the coordinates
        {0, 0, CapSampled1D, 1}, {0, 1, CapSampled1D, 2}, {1, 0, 0, 2}, {1, 1, 0, 3}, {2, 0, 0, 3}, {3, 0, 0, 3}, {3, 1, CapSampledCubeArray, 4}, {4, 0, CapSampledRect, 2}};
    for (const auto& c : kCases) {
        Shader s;
        const Id f = s.t_float(), v4 = s.t_vec(f, 4), image = s.type(OpTypeImage, {f, c.dimension, 0, c.arrayed, 0, 1, 0}), type = s.type(OpTypeSampledImage, {image});
        Value coordinates{'f', {}};
        for (uint32_t i = 0; i < c.numbers; ++i) coordinates.words.push_back(bits(float(i + 1)));
        const Id at = s.make(coordinates);
        s.give(0, s.op_id(OpImageSampleImplicitLod, v4, {s.load(type, s.buffer(UniformConstant, type, 0)), at}), F(0, 0, 0, 0));
        if (c.capability) {
            CHECK(has(refusal(Shader(s).done()), std::string("this image needs the capability ") + isa::name_of('C', c.capability)));
            s.capability(c.capability);
        }
        Invocation io;
        SampleRequest asked;
        io.sample = [&](const SampleRequest& r) { asked = r; return Vec4{4, 3, 2, 1}; };
        CHECK(run(s.done(), io) && same(F(4, 3, 2, 1), io.outputs[0], "the texel"));
        Vec4 wanted{};
        for (uint32_t i = 0; i < c.numbers; ++i) wanted[i] = float(i + 1);
        CHECK(asked.at == wanted && asked.dimension == c.dimension && asked.arrayed == (c.arrayed != 0));
    }
}

// Reads a built-in variable and hands it on: through a location, or, from a compute shader, through a buffer.
static void read_builtin(uint32_t model, uint32_t builtin, const Value& value, const Words& capabilities, const char* extension = nullptr) {
    Shader s(model);
    for (const uint32_t c : capabilities) s.capability(c);
    if (extension) s.extension(extension);
    const Id type = s.type_of(value), v = s.global(Input, type);
    s.decorate(v, {DecBuiltIn, builtin});
    const Id got = s.load(type, v);
    const uint32_t count = uint32_t(value.words.size());
    if (model == kCompute) {
        const Id u = s.t_uint(), array = s.own_type(OpTypeArray, {u, s.u32(count)}), block = s.own_type(OpTypeStruct, {array});
        s.decorate(array, {DecArrayStride, 4});
        s.decorate(block, {DecBufferBlock});
        s.decorate_member(block, 0, {DecOffset, 0});
        const Id buffer = s.buffer(Uniform, block, 0);
        for (uint32_t i = 0; i < count; ++i) s.op(OpStore, {s.at(Uniform, u, buffer, {s.u32(0), s.u32(i)}), count == 1 ? got : s.op_id(OpCompositeExtract, u, {got, i})});
    } else s.give(0, got, value);
    Invocation io;
    io.buffers[0].resize(4 * count);
    for (uint32_t i = 0; i < count; ++i) io.builtins[builtin][i] = value.words[i];
    const std::string name = isa::name_of('b', builtin);
    CHECK(run(s.done(), io));
    Bits4 result = io.outputs[0];
    if (model == kCompute) std::memcpy(result.data(), io.buffers[0].data(), 4 * count);
    CHECK(same(value, result, name));
}

TEST_CASE(built_in_inputs) {
    const char parameters[] = "SPV_KHR_shader_draw_parameters";
    read_builtin(kVertex, BiVertexIndex, I(7), {});
    read_builtin(kVertex, BiInstanceIndex, I(8), {});
    read_builtin(kVertex, BiBaseVertex, I(-9), {CapDrawParameters}, parameters);
    read_builtin(kVertex, BiBaseInstance, I(10), {CapDrawParameters}, parameters);
    read_builtin(kFragment, BiFragCoord, F(1.5, 2.5, 0.25, 1), {});
    read_builtin(kFragment, BiPointCoord, F(0.25, 0.75), {});
    read_builtin(kFragment, BiFrontFacing, B(true), {});
    read_builtin(kFragment, BiHelperInvocation, B(true), {});
    read_builtin(kFragment, BiPrimitiveId, I(11), {CapGeometry});
    read_builtin(kFragment, BiLayer, I(12), {CapGeometry});
    read_builtin(kFragment, BiViewportIndex, I(13), {CapMultiViewport});
    read_builtin(kFragment, BiSampleId, I(3), {CapSampleRateShading});
    read_builtin(kFragment, BiSamplePosition, F(0.125, 0.875), {CapSampleRateShading});
    read_builtin(kCompute, BiNumWorkgroups, U(4, 5, 6), {});
    read_builtin(kCompute, BiWorkgroupId, U(1, 2, 3), {});
    read_builtin(kCompute, BiLocalInvocationId, U(7, 8, 9), {});
    read_builtin(kCompute, BiGlobalInvocationId, U(10, 11, 12), {});
    read_builtin(kCompute, BiLocalInvocationIndex, U(13), {});
}

TEST_CASE(built_in_outputs) {
    Shader s(kVertex);
    for (const uint32_t c : {CapGeometry, CapMultiViewport, CapCullDistance}) s.capability(c);
    const Id i32 = s.t_int(), distances = s.t_array(s.t_float(), 2);
    const auto put = [&](uint32_t builtin, Id type, Id value) { const Id v = s.global(Output, type); s.decorate(v, {DecBuiltIn, builtin}); s.op(OpStore, {v, value}); };
    put(BiLayer, i32, s.i32(2));
    put(BiViewportIndex, i32, s.i32(3));
    put(BiCullDistance, distances, s.constant(OpConstantComposite, distances, {s.f32(-1), s.f32(0.5f)}));
    const Id place = s.global(Output, s.t_vec(s.t_float(), 4));
    s.decorate(place, {DecBuiltIn, BiPosition});
    s.decorate(place, {DecInvariant});
    s.op(OpStore, {place, s.make(F(1, 2, 3, 4))});
    Invocation io;
    CHECK(run(s.done(), io));
    CHECK(same(I(2), io.builtin_outputs[BiLayer], "Layer") && same(I(3), io.builtin_outputs[BiViewportIndex], "ViewportIndex") && same(F(-1, 0.5), io.builtin_outputs[BiCullDistance], "CullDistance"));
    CHECK(io.position == (Vec4{1, 2, 3, 4}) && io.builtin_outputs.size() == 3 && io.outputs.empty());
}

TEST_MAIN_BEGIN
RUN(words_for_debuggers);
RUN(decorations_without_effect);
RUN(what_may_not_be_written);
RUN(every_kind_of_image);
RUN(built_in_inputs);
RUN(built_in_outputs);
TEST_MAIN_END
