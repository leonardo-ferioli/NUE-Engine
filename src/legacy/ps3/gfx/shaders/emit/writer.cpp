#include "shaders/emit/writer.hpp"

#include "nue_legacy/ps3/gfx/shaders.hpp"

#include <limits>

namespace nue::legacy::ps3::rsx::shaders {
using namespace spirv;

Id Writer::infinity(uint32_t n) { return number(std::numeric_limits<float>::infinity(), n); }
Id Writer::not_a_number() { return from_bits(u32(0x7FC00000), 1); }

Id Writer::at(uint32_t storage, Id type, Id base, const Words& indices) {
    Words w{base};
    w.insert(w.end(), indices.begin(), indices.end());
    return op_id(OpAccessChain, t_ptr(storage, type), w);
}

Id Writer::first(Id v, uint32_t n) {
    if (n == 1) return part(v, 0);
    if (n == 4) return v;
    return n == 2 ? shuffle(floats(2), v, v, 4, {0, 1}) : shuffle(floats(3), v, v, 4, {0, 1, 2});
}

Id Writer::first_words(Id v, uint32_t n) {
    if (n == 1) return extract(t_uint(), v, 0);
    if (n == 4) return v;
    return n == 2 ? shuffle(uints(2), v, v, 4, {0, 1}) : shuffle(uints(3), v, v, 4, {0, 1, 2});
}

Id Writer::swizzle(Id v, const Swizzle& s) { return s == kIdentity ? v : shuffle(floats(), v, v, 4, {s[0], s[1], s[2], s[3]}); }

Id Writer::merge(Id type, Id before, Id after, uint32_t mask) {
    if ((mask & 15) == 15) return after;
    if (!(mask & 15)) return before;
    Words parts;
    for (uint32_t i = 0; i < 4; ++i) parts.push_back(mask >> i & 1 ? 4 + i : i);
    return shuffle(type, before, after, 4, parts);
}

Id Writer::meets(Id v, uint32_t condition) {
    static constexpr uint32_t kComparisons[8] = {0, OpFOrdLessThan, OpFOrdEqual, OpFOrdLessThanEqual, OpFOrdGreaterThan, OpFUnordNotEqual, OpFOrdGreaterThanEqual, 0};
    if (condition == 0 || condition >= 7) {
        const Id b = constant(condition ? OpConstantTrue : OpConstantFalse, t_bool(), {});
        return constant(OpConstantComposite, bools(), {b, b, b, b});
    }
    return compare(kComparisons[condition], v, number(0));
}

void Resources::uniforms(std::initializer_list<Member> members, uint32_t bytes) { members_ = members; bytes_ = bytes; }

Id Resources::uniform(uint32_t member, Id index) {
    if (!block_) {
        Module::Words types;
        for (const Member& m : members_) {
            const Id vec4 = m.whole_numbers ? w_.uints() : w_.floats();
            if (!m.count) { types.push_back(vec4); continue; }
            const Id array = w_.own_type(OpTypeArray, {vec4, w_.u32(m.count)});
            w_.decorate(array, {DecArrayStride, 16});
            types.push_back(array);
        }
        const Id block = w_.own_type(OpTypeStruct, types);
        w_.decorate(block, {DecBlock});
        for (uint32_t i = 0; i < members_.size(); ++i) w_.decorate_member(block, i, {DecOffset, members_[i].offset});
        block_ = w_.global(Uniform, block);
    }
    const Member& m = members_.at(member);
    const Id vec4 = m.whole_numbers ? w_.uints() : w_.floats();
    Module::Words indices{w_.u32(member)};
    if (m.count) indices.push_back(index ? index : w_.u32(0));
    return w_.load(vec4, w_.at(Uniform, vec4, block_, indices));
}

Id Resources::texel(uint32_t unit, uint32_t texture_class, uint32_t op, Id coordinate, Id reference, uint32_t operands, const Module::Words& arguments) {
    static constexpr uint32_t kDimensions[4] = {1, 0, 3, 2};                         // of SPIR-V, by TextureClass
    Unit& u = units_[unit];
    const bool compares = texture_class & kTextureCompare;
    const Id sampler_type = w_.type(OpTypeSampler, {});
    if (!u.texture) {
        if ((texture_class & 3) == kTexture1D) w_.capability(CapSampled1D);
        u.texture_class = texture_class;
        u.image_type = w_.type(OpTypeImage, {w_.t_float(), kDimensions[texture_class & 3], compares ? 1u : 0u, 0, 0, 1, 0});
        u.texture = w_.global(UniformConstant, u.image_type);
        u.sampler = w_.global(UniformConstant, sampler_type);
    }
    const Id image = w_.load(u.image_type, u.texture), sampler = w_.load(sampler_type, u.sampler);
    const Id pair = w_.op_id(OpSampledImage, w_.type(OpTypeSampledImage, {u.image_type}), {image, sampler});
    Module::Words w{pair, coordinate};
    if (reference) w.push_back(reference);
    if (operands) { w.push_back(operands); w.insert(w.end(), arguments.begin(), arguments.end()); }
    return w_.op_id(op, reference ? w_.t_float() : w_.floats(), w);
}

void Resources::number_them() {
    using d3d11x::BindingKind;
    using d3d11x::dxbc::ResourceDim;
    using d3d11x::dxbc::ReturnType;
    static constexpr ResourceDim kDims[4] = {ResourceDim::Texture2D, ResourceDim::Texture1D, ResourceDim::TextureCube, ResourceDim::Texture3D};
    uint32_t next = 0;
    const auto bind = [&](Id variable) { w_.decorate(variable, {DecDescriptorSet, 0}); w_.decorate(variable, {DecBinding, next}); return next++; };
    if (block_) shader_.bindings.push_back({BindingKind::ConstantBuffer, 0, bind(block_), ResourceDim::Unknown, ReturnType::None, bytes_, false, false});
    for (const auto& [slot, u] : units_) {
        const bool compares = u.texture_class & kTextureCompare;
        shader_.bindings.push_back({BindingKind::Texture, slot, bind(u.texture), kDims[u.texture_class & 3], ReturnType::Float, 0, compares, false});
    }
    for (const auto& [slot, u] : units_) {
        const bool compares = u.texture_class & kTextureCompare;
        shader_.bindings.push_back({BindingKind::Sampler, slot, bind(u.sampler), ResourceDim::Unknown, ReturnType::None, 0, compares, false});
    }
}

}  // namespace nue::legacy::ps3::rsx::shaders
