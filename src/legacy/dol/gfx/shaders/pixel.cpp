#include "shaders/pixel.hpp"

#include <cstddef>
#include <utility>

namespace nue::legacy::dol::gx {

d3d11x::TranslatedShader make_pixel_shader(const PixelKey& key) { return shaders::PixelShader(key).make(); }

namespace shaders {
using namespace spirv;
using d3d11x::BindingKind;
using d3d11x::dxbc::ResourceDim;
using d3d11x::dxbc::ReturnType;

static constexpr UniformMember kMembers[] = {                       // in the order of PixelShader::Member
    {offsetof(PixelUniforms, registers), 4, true},        {offsetof(PixelUniforms, constants), 4, true},       {offsetof(PixelUniforms, texture_size), 8, false},
    {offsetof(PixelUniforms, coordinate_scale), 8, true}, {offsetof(PixelUniforms, indirect_matrix), 6, true}, {offsetof(PixelUniforms, fog_color), 1, false},
    {offsetof(PixelUniforms, fog), 1, false},             {offsetof(PixelUniforms, alpha_reference), 1, true}, {offsetof(PixelUniforms, z_bias), 1, true},
    {offsetof(PixelUniforms, fog_range), 3, false},       {offsetof(PixelUniforms, target), 1, false},
};

PixelShader::PixelShader(const PixelKey& key) : key_(key), c_(kFragment) {
    out_.kind = d3d11x::dxbc::ShaderKind::Pixel;
    c_.uniforms(0, kMembers);
    out_.bindings.push_back({BindingKind::ConstantBuffer, 0, 0, ResourceDim::Unknown, ReturnType::None, uint32_t(sizeof(PixelUniforms)), false, false});
    c_.m.execution_mode({7});                                       // OriginUpperLeft
    if (key.early_depth) c_.m.execution_mode({9});                  // EarlyFragmentTests
}

PixelShader::Color PixelShader::raster(uint32_t channel) {
    const Id value = c_.input(channel, c_.t_real(4));
    Color out;
    for (uint32_t i = 0; i < 4; ++i) out[i] = c_.is_byte(c_.rounded(c_.fmul(c_.fclamp(c_.part(value, i), 0, 1), c_.real(255))));
    return out;
}

Id PixelShader::place(uint32_t axis) { return c_.part(c_.builtin_input(BiFragCoord, c_.t_real(4)), axis); }
Id PixelShader::console_place(uint32_t axis) { return c_.fmul(place(axis), c_.real_uniform(kTarget, 0, 1 + axis)); }

PixelShader::Pair PixelShader::texels(uint32_t coordinate) {
    if (coordinate >= coordinate_count(key_.general)) return {c_.real(0), c_.real(0)};               // the draw has none at all
    const Id value = c_.input(2 + coordinate, c_.t_real(3)), q = c_.part(value, 2);
    const Id divisor = c_.select_real(c_.fequal(q, c_.real(0)), c_.real(1), q);                      // q = 0: not projected
    Pair out;
    for (uint32_t i = 0; i < 2; ++i) out[i] = c_.fmul(c_.fdiv(c_.part(value, i), divisor), c_.to_real(c_.whole_uniform(kCoordinateScale, coordinate, i)));
    return out;
}

PixelShader::Pair PixelShader::fixed(uint32_t coordinate) {
    if (coordinate >= coordinate_count(key_.general)) return {c_.number(0), c_.number(0)};
    const Pair real = texels(coordinate);
    Pair out;
    // The console keeps 24 bits; what is far outside only has to fit until those are cut out
    for (uint32_t i = 0; i < 2; ++i) out[i] = c_.to_whole(c_.fclamp(c_.fmul(real[i], c_.real(128)), -1073741824.0f, 1073741824.0f));
    return out;
}

PixelShader::Color PixelShader::sample(uint32_t map, const Pair& at, const Pair* lod_from) {
    Module& m = c_.m;
    const Id image_type = m.type(OpTypeImage, {m.t_float(), 1 /* 2D */, 0, 0, 0, 1 /* with a sampler */, 0}), sampler_type = m.type(OpTypeSampler, {});
    if (!images_[map]) {
        const auto bound = [&](Id type, BindingKind kind, ResourceDim dim, ReturnType returns) {
            const Id variable = m.global(UniformConstant, type);
            m.decorate(variable, {DecDescriptorSet, 0});
            m.decorate(variable, {DecBinding, next_binding_});
            out_.bindings.push_back({kind, map, next_binding_++, dim, returns, 0, false, false});
            return variable;
        };
        images_[map] = bound(image_type, BindingKind::Texture, ResourceDim::Texture2D, ReturnType::Float);
        samplers_[map] = bound(sampler_type, BindingKind::Sampler, ResourceDim::Unknown, ReturnType::None);
    }
    const Id texture = m.pure(OpSampledImage, m.type(OpTypeSampledImage, {image_type}),
                              {m.pure(OpLoad, image_type, {images_[map]}), m.pure(OpLoad, sampler_type, {samplers_[map]})});
    const Id size = c_.uniform(kTextureSize, map);
    Id part[2], from[2];
    for (uint32_t i = 0; i < 2; ++i) {
        const Id share = c_.part(size, 2 + i);                      // of one texel; the coordinate counts texels of 128 steps, also where the texture is not as large as it thinks
        part[i] = c_.fmul(c_.to_real(at[i]), c_.fmul(share, c_.real(1.0f / 128.0f)));
        if (lod_from) from[i] = c_.fmul((*lod_from)[i], share);
    }
    Id texel;
    if (lod_from) {
        const Id plain = c_.vector({from[0], from[1]});
        const Id across = m.pure(OpDPdx, c_.t_real(2), {plain}), down = m.pure(OpDPdy, c_.t_real(2), {plain});
        texel = m.pure(OpImageSampleExplicitLod, c_.t_real(4), {texture, c_.vector({part[0], part[1]}), IoGrad, across, down});
    } else texel = m.pure(OpImageSampleImplicitLod, c_.t_real(4), {texture, c_.vector({part[0], part[1]})});
    Color out;
    for (uint32_t i = 0; i < 4; ++i) out[i] = c_.is_byte(c_.rounded(c_.fmul(c_.part(texel, i), c_.real(255))));
    return out;
}

d3d11x::TranslatedShader PixelShader::make() {
    for (uint32_t r = 0; r < 4; ++r)
        for (uint32_t i = 0; i < 4; ++i) registers_[r][i] = c_.whole_uniform(kRegisters, r, i);
    coordinates();
    for (uint32_t n = 0; n < stage_count(key_.general); ++n) stage(n);
    end();
    out_.spirv = c_.finish();
    return std::move(out_);
}

}  // namespace shaders
}  // namespace nue::legacy::dol::gx
