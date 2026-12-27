// The interpreter of generated shaders (spirv_eval.hpp) on two shaders written by hand with the module writer: a loop over a constant, a phi, a discard, a texture.
#include "nue_test.h"
#include "spirv_eval.hpp"

using namespace nue::legacy::xbox::gfx;
using xbox_test::SpirvEval;

struct Types { spv::Id f, v4, u, b; };
static Types types(spv::Module& m) { m.capability(spv::CapShader); return {m.t_float(), m.t_vec(m.t_float(), 4), m.t_uint(), m.t_bool()}; }

// position = in0 + 3 * constants[2]; out0 = (1, 0, y, y) with y = max(position.x, 10); out1.x = 5 or 6, by the sign of in0.y
static std::vector<uint32_t> vertex_shader_by_hand() {
    spv::Module m;
    const Types t = types(m);
    const spv::Id array = m.own_type(spv::OpTypeArray, {t.v4, m.u32(8)}), block = m.own_type(spv::OpTypeStruct, {array});
    m.decorate(array, {spv::DecArrayStride, 16});
    m.decorate(block, {spv::DecBlock});
    m.decorate_member(block, 0, {spv::DecOffset, 0});
    const spv::Id buffer = m.global(spv::Uniform, block);
    m.decorate(buffer, {spv::DecDescriptorSet, 0});
    m.decorate(buffer, {spv::DecBinding, 0});
    const spv::Id in = m.global(spv::Input, t.v4), position = m.global(spv::Output, t.v4), out0 = m.global(spv::Output, t.v4), out1 = m.global(spv::Output, t.v4);
    m.decorate(in, {spv::DecLocation, 0});
    m.decorate(position, {spv::DecBuiltIn, spv::BiPosition});
    m.decorate(out0, {spv::DecLocation, 0});
    m.decorate(out1, {spv::DecLocation, 1});

    const spv::Id i = m.local(t.u), sum = m.local(t.v4);
    const spv::Id head = m.new_id(), body = m.new_id(), more = m.new_id(), done = m.new_id();
    const spv::Id given = m.op_id(spv::OpLoad, t.v4, {in});
    const spv::Id where = m.op_id(spv::OpAccessChain, m.t_ptr(spv::Uniform, t.v4), {buffer, m.i32(0), m.i32(2)});
    const spv::Id constant = m.op_id(spv::OpLoad, t.v4, {where});
    m.op(spv::OpStore, {i, m.u32(0)});
    m.op(spv::OpStore, {sum, given});
    m.op(spv::OpBranch, {head});
    m.op(spv::OpLabel, {head});
    const spv::Id n = m.op_id(spv::OpLoad, t.u, {i});
    const spv::Id again = m.op_id(spv::OpULessThan, t.b, {n, m.u32(3)});
    m.op(spv::OpLoopMerge, {done, more, 0});
    m.op(spv::OpBranchConditional, {again, body, done});
    m.op(spv::OpLabel, {body});
    m.op(spv::OpStore, {sum, m.op_id(spv::OpFAdd, t.v4, {m.op_id(spv::OpLoad, t.v4, {sum}), constant})});
    m.op(spv::OpBranch, {more});
    m.op(spv::OpLabel, {more});
    m.op(spv::OpStore, {i, m.op_id(spv::OpIAdd, t.u, {n, m.u32(1)})});
    m.op(spv::OpBranch, {head});
    m.op(spv::OpLabel, {done});
    const spv::Id result = m.op_id(spv::OpLoad, t.v4, {sum});
    m.op(spv::OpStore, {position, result});
    const spv::Id y = m.ext(spv::GFMax, t.f, {m.extract(t.f, result, 0), m.f32(10)});
    const spv::Id color = m.construct(t.v4, {y, y, m.f32(0), m.f32(1)});
    m.op(spv::OpStore, {out0, m.shuffle(t.v4, color, color, 4, {3, 2, 1, 0})});

    const spv::Id low = m.new_id(), high = m.new_id(), join = m.new_id();
    const spv::Id negative = m.op_id(spv::OpFOrdLessThan, t.b, {m.extract(t.f, given, 1), m.f32(0)});
    m.op(spv::OpSelectionMerge, {join, 0});
    m.op(spv::OpBranchConditional, {negative, low, high});
    m.op(spv::OpLabel, {low});
    m.op(spv::OpBranch, {join});
    m.op(spv::OpLabel, {high});
    m.op(spv::OpBranch, {join});
    m.op(spv::OpLabel, {join});
    const spv::Id chosen = m.op_id(spv::OpPhi, t.f, {m.f32(5), low, m.f32(6), high});
    m.op(spv::OpStore, {out1, m.construct(t.v4, {chosen, m.f32(0), m.f32(0), m.f32(0)})});
    m.op(spv::OpReturn, {});
    return m.finish(0);
}

// out0 = texture(in0.xy); discards when its alpha is below one half
static std::vector<uint32_t> fragment_shader_by_hand() {
    spv::Module m;
    const Types t = types(m);
    m.execution_mode({7});                                                          // origin at the top left
    const spv::Id image = m.type(spv::OpTypeImage, {t.f, 1, 0, 0, 0, 1, 0}), sampler = m.type(spv::OpTypeSampler, {}), both = m.type(spv::OpTypeSampledImage, {image});
    const spv::Id texture = m.global(spv::UniformConstant, image), filter = m.global(spv::UniformConstant, sampler);
    const spv::Id in = m.global(spv::Input, t.v4), out = m.global(spv::Output, t.v4);
    uint32_t binding = 1;
    for (const spv::Id id : {texture, filter}) { m.decorate(id, {spv::DecDescriptorSet, 0}); m.decorate(id, {spv::DecBinding, binding++}); }
    m.decorate(in, {spv::DecLocation, 5});
    m.decorate(out, {spv::DecLocation, 0});
    const spv::Id at = m.op_id(spv::OpLoad, t.v4, {in}), a = m.op_id(spv::OpLoad, image, {texture}), b = m.op_id(spv::OpLoad, sampler, {filter});
    const spv::Id joined = m.op_id(spv::OpSampledImage, both, {a, b});
    const spv::Id color = m.op_id(spv::OpImageSampleImplicitLod, t.v4, {joined, m.shuffle(m.t_vec(t.f, 2), at, at, 4, {0, 1})});
    const spv::Id dead = m.new_id(), alive = m.new_id();
    const spv::Id thin = m.op_id(spv::OpFOrdLessThan, t.b, {m.extract(t.f, color, 3), m.f32(0.5f)});
    m.op(spv::OpSelectionMerge, {alive, 0});
    m.op(spv::OpBranchConditional, {thin, dead, alive});
    m.op(spv::OpLabel, {dead});
    m.op(spv::OpKill, {});
    m.op(spv::OpLabel, {alive});
    m.op(spv::OpStore, {out, color});
    m.op(spv::OpReturn, {});
    return m.finish(4);
}

TEST_CASE(vertex) {
    const std::vector<uint32_t> words = vertex_shader_by_hand();
    xbox_test::keep_shader("vertex_eval_vertex", words);
    SpirvEval e(words);
    e.constants = {{1, 1, 1, 1}, {1, 1, 1, 1}, {10, 0, 0, 0}};
    e.inputs[0] = {1, 2, 3, 1};
    const bool ran = e.run();
    if (!ran) std::printf("  %s\n", e.error.c_str());
    CHECK(ran);
    CHECK((e.position == SpirvEval::Vec4{31, 2, 3, 1}));
    CHECK((e.outputs[0] == SpirvEval::Vec4{1, 0, 31, 31}));
    CHECK_EQ(e.outputs[1][0], 6.0f);
    e.inputs[0] = {-30, -2, 3, 1};
    CHECK(e.run());
    CHECK((e.outputs[0] == SpirvEval::Vec4{1, 0, 10, 10}));
    CHECK_EQ(e.outputs[1][0], 5.0f);
}
TEST_CASE(fragment) {
    const std::vector<uint32_t> words = fragment_shader_by_hand();
    xbox_test::keep_shader("vertex_eval_fragment", words);
    SpirvEval e(words);
    e.inputs[5] = {0.25f, 0.75f, 0, 1};
    float alpha = 1;
    uint32_t asked = 0;
    e.sample = [&](uint32_t binding, const SpirvEval::Vec4& at, float lod) { asked = binding; CHECK(lod != lod); return SpirvEval::Vec4{at[0], at[1], 0, alpha}; };
    const bool ran = e.run();
    if (!ran) std::printf("  %s\n", e.error.c_str());
    CHECK(ran);
    CHECK_EQ(asked, 1u);
    CHECK((e.outputs[0] == SpirvEval::Vec4{0.25f, 0.75f, 0, 1}));
    alpha = 0.25f;
    CHECK(!e.run() && e.error.empty());
}
TEST_CASE(refuses) {
    const std::vector<uint32_t> nothing = {1, 2, 3};
    SpirvEval e(nothing);
    CHECK(!e.run() && !e.error.empty());
}

TEST_MAIN_BEGIN
    RUN(vertex);
    RUN(fragment);
    RUN(refuses);
TEST_MAIN_END
