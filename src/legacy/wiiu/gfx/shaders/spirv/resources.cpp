// What the program reads and writes besides its inputs and outputs, and where each thing is bound. Declared at the first use; numbered at the end: constants, textures, samplers,
// buffers of a compute program, without gaps from TranslateOptions::first_binding.
#include "shaders/spirv/translator.hpp"

#include <algorithm>

namespace nue::legacy::wiiu::latte::translation {

using d3d11x::dxbc::ResourceDim;
using d3d11x::dxbc::ReturnType;

void Translator::bind(Id variable, uint32_t binding) {
    c_.m.decorate(variable, {DecDescriptorSet, options_.descriptor_set});
    c_.m.decorate(variable, {DecBinding, binding});
}

Id Translator::buffer_variable(Id array, bool uniform, bool read_only) {
    Module& m = c_.m;
    const Id block = m.own_type(OpTypeStruct, {array});
    m.decorate(block, {uniform ? DecBlock : DecBufferBlock});
    m.decorate_member(block, 0, {DecOffset, 0});
    if (read_only && !uniform) m.decorate_member(block, 0, {DecNonWritable});
    return m.global(Uniform, block);
}

Translator::Block& Translator::block(ConstantUse::Kind kind, uint32_t index, uint32_t vec4s) {
    Block& b = blocks_[uint32_t(kind) << 8 | index];
    if (b.variable) return b;
    Module& m = c_.m;
    b.kind = kind;
    b.index = index;
    b.vec4s = std::max(vec4s, 1u);
    const Id size = m.u32(b.vec4s), array = m.own_type(OpTypeArray, {c_.vec(c_.t_u, 4), size});
    m.decorate(array, {DecArrayStride, 16});
    b.variable = buffer_variable(array, b.vec4s * 16 <= options_.max_uniform_range, true);
    return b;
}
Id Translator::block_word(Block& b, Id vec4, uint32_t channel) {
    Module& m = c_.m;
    const Id at = m.pure(OpAccessChain, m.t_ptr(Uniform, c_.t_u), {b.variable, c_.u(0), vec4, c_.u(channel)});
    return m.pure(OpLoad, c_.t_u, {at});                   // nobody writes it while the program runs
}
Id Translator::layer(uint32_t word) { return block_word(block(ConstantUse::Layer, 0, sizeof(LayerConstants) / 16), c_.u(word / 4), word % 4); }

Translator::Texture& Translator::texture(uint32_t unit) {
    if (unit >= key_.textures.size()) stop("texture unit %u: there are 16", unit);
    Texture& t = textures_[unit];
    if (t.variable) return t;
    Module& m = c_.m;
    t.unit = unit;
    t.dimension = key_.textures[unit] & 7;
    t.number = key_.textures[unit] >> 3 & 3;
    t.comparison = uses_.compared[unit];
    if (t.number == 3) stop("texture unit %u: the key says no kind of number", unit);
    static constexpr struct { uint8_t dimension, arrayed, samples; } kShapes[8] = {{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {3, 0, 0}, {0, 1, 0}, {1, 1, 0}, {1, 0, 1}, {1, 1, 1}};
    const auto& s = kShapes[t.dimension];
    if (s.dimension == 0) m.capability(CapSampled1D);
    const Id scalar = t.number == 0 ? c_.t_f : t.number == 1 ? c_.t_u : c_.t_i;
    t.type = m.type(OpTypeImage, {scalar, s.dimension, t.comparison ? 1u : 0u, s.arrayed, s.samples, 1, 0});
    t.variable = m.global(UniformConstant, t.type);
    return t;
}
Id Translator::sampler(uint32_t n, bool comparison) {
    if (n >= d3d11x::kSamplers) stop("sampler %u: there are 16", n);
    Sampler& s = samplers_[uint32_t(comparison) << 8 | n];
    if (!s.variable) s = {c_.m.global(UniformConstant, c_.m.type(OpTypeSampler, {})), n, comparison};
    return s.variable;
}

Translator::Raw& Translator::raw(BufferUse::Kind kind, uint32_t index) {
    Raw& r = raws_[uint32_t(kind) << 8 | index];
    if (r.variable) return r;
    r.kind = kind;
    r.index = index;
    const Id array = c_.m.own_type(OpTypeRuntimeArray, {c_.t_u});
    c_.m.decorate(array, {DecArrayStride, 4});
    r.variable = buffer_variable(array, false, kind != BufferUse::Stream);
    return r;
}
Id Translator::raw_word(Raw& r, Id word) {
    return c_.m.pure(OpLoad, c_.t_u, {c_.m.pure(OpAccessChain, c_.m.t_ptr(Uniform, c_.t_u), {r.variable, c_.u(0), word})});
}

void Translator::finish_bindings() {
    d3d11x::TranslatedShader& s = out_.shader;
    uint32_t next = options_.first_binding;
    uint8_t slot = 0;
    for (auto& [_, b] : blocks_) {
        const uint32_t bytes = b.vec4s * 16;
        if (slot >= d3d11x::kConstantBuffers) stop("the program reads more than %u blocks of constants", unsigned(d3d11x::kConstantBuffers));
        const BindingKind kind = bytes <= options_.max_uniform_range ? BindingKind::ConstantBuffer : BindingKind::ConstantBufferStorage;
        s.bindings.push_back({kind, slot, next, ResourceDim::Unknown, ReturnType::None, bytes, false, false});
        out_.constants.push_back({b.kind, uint8_t(b.index), slot++, bytes});
        bind(b.variable, next++);
    }
    static constexpr ResourceDim kDims[8] = {ResourceDim::Texture1D, ResourceDim::Texture2D, ResourceDim::Texture3D, ResourceDim::TextureCube, ResourceDim::Texture1DArray,
                                             ResourceDim::Texture2DArray, ResourceDim::Texture2DMS, ResourceDim::Texture2DMSArray};
    static constexpr ReturnType kNumbers[3] = {ReturnType::Float, ReturnType::Uint, ReturnType::Sint};
    for (auto& [_, t] : textures_) {
        s.bindings.push_back({BindingKind::Texture, t.unit, next, kDims[t.dimension], kNumbers[t.number], 0, t.comparison, false});
        bind(t.variable, next++);
    }
    // A sampler has its own number as its slot. One that is used with and without a comparison needs a second slot: the first that no other sampler has.
    uint32_t taken = 0;
    for (auto& [_, a] : samplers_) taken |= 1u << a.sampler;
    for (auto& [_, a] : samplers_) {
        uint32_t place = a.sampler;
        if (a.comparison && samplers_.count(a.sampler)) {
            for (place = 0; place < d3d11x::kSamplers && (taken >> place & 1); ++place) {}
            if (place == d3d11x::kSamplers) stop("the program uses all 16 samplers, and one of them in two ways");
            taken |= 1u << place;
        }
        s.bindings.push_back({BindingKind::Sampler, place, next, ResourceDim::Unknown, ReturnType::None, 0, a.comparison, false});
        out_.samplers.push_back({uint8_t(a.sampler), uint8_t(place), a.comparison});
        bind(a.variable, next++);
    }
    for (auto& [_, r] : raws_) {
        const bool written = r.kind == BufferUse::Stream;
        const uint32_t place = written ? r.index : r.kind == BufferUse::Indices ? 32 : 16 + r.index;
        s.bindings.push_back({written ? BindingKind::StorageBuffer : BindingKind::StorageRead, place, next, ResourceDim::RawBuffer, ReturnType::None, 0, false, written});
        out_.buffers.push_back({r.kind, uint8_t(r.index), uint8_t(place)});
        bind(r.variable, next++);
    }
}

}  // namespace nue::legacy::wiiu::latte::translation
