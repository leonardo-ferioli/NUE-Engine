#include "fragment/writer.hpp"

#include "fragment/layout.hpp"

namespace nue::legacy::xbox::gfx::frag {

namespace {
constexpr uint32_t kOriginUpperLeft = 7, kDepthReplacing = 12;      // execution modes
constexpr uint32_t kFragment = 4;                                   // execution model
}

Writer::Writer() : c(kRows, 0) {
    made_.kind = nue::d3d11x::dxbc::ShaderKind::Pixel;
    nue::d3d11x::ShaderBinding b;                                   // its variable is Code's
    b.kind = nue::d3d11x::BindingKind::ConstantBuffer;
    b.size = kRows * 16;
    made_.bindings.push_back(b);
    c.module().execution_mode({kOriginUpperLeft});
}

Val Writer::input(uint32_t location, bool flat) {
    spv::Module& m = c.module();
    auto [it, fresh] = inputs_.try_emplace(location, 0);
    if (fresh) {
        it->second = m.global(spv::Input, c.type(4));
        m.decorate(it->second, {spv::DecLocation, location});
        if (flat) m.decorate(it->second, {spv::DecFlat});
    }
    return {&c, m.pure(spv::OpLoad, c.type(4), {it->second}), 4};
}

spv::Id Writer::builtin(uint32_t which, spv::Id type) {
    spv::Module& m = c.module();
    auto [it, fresh] = builtins_.try_emplace(which, 0);
    if (fresh) {
        it->second = m.global(spv::Input, type);
        m.decorate(it->second, {spv::DecBuiltIn, which});
    }
    return m.pure(spv::OpLoad, type, {it->second});
}
Cond Writer::front_facing() { return {&c, builtin(spv::BiFrontFacing, c.cond_type(1)), 1}; }
Val Writer::inverse_w() { return Val{&c, builtin(spv::BiFragCoord, c.type(4)), 4}[3]; }

Val Writer::stage_row(uint32_t stage, uint32_t row) { return c.row(kRowStage + stage * kRowsOfStage + row); }

void Writer::bind(spv::Id variable, nue::d3d11x::ShaderBinding binding) {
    binding.binding = uint32_t(made_.bindings.size());
    c.module().decorate(variable, {spv::DecDescriptorSet, 0});
    c.module().decorate(variable, {spv::DecBinding, binding.binding});
    made_.bindings.push_back(binding);
}

// The stages are written in their order, and each of them reads its own texture: the numbers of the bindings follow from that.
const Writer::Texture& Writer::texture(uint32_t stage, Shape shape) {
    using nue::d3d11x::BindingKind;
    using nue::d3d11x::dxbc::ResourceDim;
    Texture& t = textures_[stage];
    if (t.image) return t;
    spv::Module& m = c.module();
    const uint32_t dimension = shape == Shape::Flat ? 1 : shape == Shape::Volume ? 2 : 3;
    t.type = m.type(spv::OpTypeImage, {m.t_float(), dimension, 0, 0, 0, 1, 0});
    t.image = m.global(spv::UniformConstant, t.type);
    t.sampler = m.global(spv::UniformConstant, m.type(spv::OpTypeSampler, {}));
    nue::d3d11x::ShaderBinding b;
    b.slot = stage;
    b.kind = BindingKind::Texture;
    b.dim = shape == Shape::Flat ? ResourceDim::Texture2D : shape == Shape::Volume ? ResourceDim::Texture3D : ResourceDim::TextureCube;
    b.type = nue::d3d11x::dxbc::ReturnType::Float;
    bind(t.image, b);
    b.kind = BindingKind::Sampler;
    b.dim = ResourceDim::Unknown;
    b.type = nue::d3d11x::dxbc::ReturnType::None;
    bind(t.sampler, b);
    return t;
}

Val Writer::sample(uint32_t stage, Shape shape, Val at, bool level0) {
    const Texture& t = texture(stage, shape);
    spv::Module& m = c.module();
    const spv::Id image = m.pure(spv::OpLoad, t.type, {t.image}), sampler = m.pure(spv::OpLoad, m.type(spv::OpTypeSampler, {}), {t.sampler});
    const spv::Id both = m.pure(spv::OpSampledImage, m.type(spv::OpTypeSampledImage, {t.type}), {image, sampler});
    if (level0) return {&c, m.pure(spv::OpImageSampleExplicitLod, c.type(4), {both, at.id, spv::IoLod, m.f32(0)}), 4};
    return {&c, m.pure(spv::OpImageSampleImplicitLod, c.type(4), {both, at.id}), 4};
}

void Writer::kill_if(Cond condition) { killed_ = killed_.id ? killed_ | condition : condition; }

nue::d3d11x::TranslatedShader Writer::finish(Val color, const Val* depth) {
    spv::Module& m = c.module();
    const spv::Id target = m.global(spv::Output, c.type(4));
    m.decorate(target, {spv::DecLocation, 0});
    if (killed_.id) {
        const spv::Id dead = m.new_id(), alive = m.new_id();
        m.op(spv::OpSelectionMerge, {alive, 0});
        m.op(spv::OpBranchConditional, {killed_.id, dead, alive});
        m.op(spv::OpLabel, {dead});
        m.op(spv::OpKill, {});
        m.op(spv::OpLabel, {alive});
        made_.uses_discard = true;
    }
    m.op(spv::OpStore, {target, color.id});
    made_.color_outputs = 1;
    if (depth) {
        const spv::Id out = m.global(spv::Output, c.type(1));
        m.decorate(out, {spv::DecBuiltIn, spv::BiFragDepth});
        m.op(spv::OpStore, {out, depth->id});
        m.execution_mode({kDepthReplacing});
        made_.writes_depth = true;
    }
    m.op(spv::OpReturn, {});
    made_.spirv = m.finish(kFragment);
    return std::move(made_);
}

// ---- on values

Val limit(Val v, float low, float high) { return least(greatest(v, v.code->number(low, v.size)), v.code->number(high, v.size)); }
Val nearest(Val v) { return {v.code, v.code->module().ext(spv::GRoundEven, v.code->type(v.size), {v.id}), v.size}; }

Cond all_of(Cond a) { return a.size == 1 ? a : Cond{a.code, a.code->module().pure(spv::OpAll, a.code->cond_type(1), {a.id}), 1}; }
Cond any_of(Cond a) { return a.size == 1 ? a : Cond{a.code, a.code->module().pure(spv::OpAny, a.code->cond_type(1), {a.id}), 1}; }
Cond truth(Code& c, bool value) { return {&c, c.module().constant(value ? spv::OpConstantTrue : spv::OpConstantFalse, c.cond_type(1), {}), 1}; }

Cond compare(uint32_t function, Val a, Val b) {
    switch (function & 7) {
        case 1: return a < b;
        case 2: return a == b;
        case 3: return b >= a;
        case 4: return a > b;
        case 5: return !(a == b);
        case 6: return a >= b;
        case 7: return truth(*a.code, true);
        default: return truth(*a.code, false);
    }
}

}  // namespace nue::legacy::xbox::gfx::frag
