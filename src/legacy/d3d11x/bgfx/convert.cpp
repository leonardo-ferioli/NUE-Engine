#include "bgfx/convert.hpp"
#include <algorithm>

namespace nue::d3d11x {

static d3d::Compare::Enum compare(Comparison c) { return d3d::Compare::Enum(std::clamp(uint32_t(c), 1u, 8u) - 1); }   // same order, from 1
static d3d::StencilFace face(const StencilFace& f) {
    const auto op = [](uint32_t v) { return d3d::StencilOp::Enum(std::clamp(v, 1u, 8u) - 1); };
    return {op(f.fail), op(f.depth_fail), op(f.pass), compare(f.comparison)};
}
static d3d::Blend::Enum factor(uint32_t v) {
    using B = d3d::Blend;
    static constexpr B::Enum table[] = {B::Zero, B::Zero, B::One, B::SrcColor, B::InvSrcColor, B::SrcAlpha, B::InvSrcAlpha, B::DstAlpha, B::InvDstAlpha, B::DstColor, B::InvDstColor,
                                        B::SrcAlphaSat, B::Zero, B::Zero, B::Factor, B::InvFactor, B::Src1Color, B::InvSrc1Color, B::Src1Alpha, B::InvSrc1Alpha};
    return v < std::size(table) ? table[v] : B::Zero;
}

d3d::TextureDesc convert(const ResourceDesc& d) {
    using T = d3d::TextureFlag;
    d3d::TextureDesc t;
    t.dim = d.kind == ResourceKind::Texture1D ? d3d::Dim::Tex1D : d.kind == ResourceKind::Texture3D ? d3d::Dim::Tex3D : d3d::Dim::Tex2D;
    const bool depth = d.bind & BindDepthStencil;
    t.format = storage_format(d.format, depth);
    t.flags = 0;
    if (d.bind & BindShaderResource) t.flags |= T::Sampled;
    if (d.bind & BindRenderTarget) t.flags |= T::ColorTarget | T::Shared;   // what is shown has to be a bgfx texture too
    if (depth) t.flags |= T::DepthTarget;
    if (d.bind & BindUnorderedAccess) t.flags |= T::Storage;
    if (d.misc & MiscTextureCube) t.flags |= T::Cube;
    if (format_info(d.format).typeless && !depth) t.flags |= T::OtherFormats;
    if (!t.flags) t.flags = T::Sampled;
    t.width = d.width; t.height = d.height; t.depth = d.depth; t.layers = d.layers; t.mips = d.mips; t.samples = d.samples;
    return t;
}

uint32_t buffer_use(const ResourceDesc& d) {
    using U = d3d::BufferUse;
    uint32_t u = 0;
    const bool raw = d.misc & (MiscStructured | MiscRawViews);
    if (d.bind & BindVertexBuffer) u |= U::Vertex;
    if (d.bind & BindIndexBuffer) u |= U::Index;
    if (d.bind & BindConstantBuffer) u |= U::Constant;
    if (d.bind & BindShaderResource) u |= raw ? U::Storage | U::TexelBuffer : U::TexelBuffer;
    if (d.bind & BindUnorderedAccess) u |= raw ? U::Storage | U::StorageTexel : U::StorageTexel;
    if (d.misc & MiscDrawIndirect) u |= U::Indirect;
    return u;
}

d3d::ViewDesc convert(const ViewDesc& v, const ResourceDesc& r) {
    using K = d3d::ViewKind;
    d3d::ViewDesc o;
    static constexpr K::Enum kinds[] = {K::Sampled, K::Storage, K::Color, K::Depth};
    o.kind = kinds[size_t(v.kind)];
    o.dim = d3d::Dim::Enum(v.dim);
    static_assert(uint32_t(ViewDim::Buffer) == d3d::Dim::Buffer && uint32_t(ViewDim::Texture2DMS) == d3d::Dim::Tex2DMS && uint32_t(ViewDim::Texture3D) == d3d::Dim::Tex3D &&
                  uint32_t(ViewDim::CubeArray) == d3d::Dim::CubeArray);
    const NativeFormat f = native_format(v.format);
    if (v.dim == ViewDim::Buffer) {
        const bool typed = !(v.flags & ViewRaw) && f.format != d3d::Format::Unknown;
        const uint32_t size = v.flags & ViewRaw ? 4 : typed ? format_info(v.format).bytes : r.stride;
        if (!typed && v.kind == ViewKind::ShaderResource) o.kind = K::Raw;
        if (typed) o.format = f.format;
        o.offset = v.first_element * size; o.size = v.elements * size;
        o.counter = v.flags & (ViewAppend | ViewCounter);
        return o;
    }
    o.mip = v.first_mip; o.mips = v.mips; o.layer = v.first_layer; o.layers = v.layers;
    if (r.bind & BindDepthStencil) o.stencil = v.kind == ViewKind::ShaderResource && f.stencil;   // the renderer picks the format of the part that is read
    else o.format = f.format;
    if (v.kind == ViewKind::ShaderResource) std::copy(f.swizzle.begin(), f.swizzle.end(), o.swizzle);
    o.readOnlyDepth = v.flags & ViewReadOnlyDepth; o.readOnlyStencil = v.flags & ViewReadOnlyStencil;
    return o;
}

d3d::SamplerDesc convert(const SamplerDesc& d) {
    const auto address = [](uint32_t a) { return d3d::Address::Enum(std::clamp(a, 1u, 5u) - 1); };
    const auto filter = [](bool linear) { return linear ? d3d::Filter::Linear : d3d::Filter::Point; };
    d3d::SamplerDesc s;
    s.mipFilter = filter(d.filter & 1); s.magFilter = filter(d.filter & 4); s.minFilter = filter(d.filter & 0x10);   // D3D11_ENCODE_BASIC_FILTER
    s.anisotropy = d.filter & 0x40 ? std::max(1u, d.max_anisotropy) : 1;
    s.comparison = (d.filter & 0x180) == 0x80; s.compare = compare(d.comparison);
    s.addressU = address(d.address_u); s.addressV = address(d.address_v); s.addressW = address(d.address_w);
    s.lodBias = d.mip_bias; s.minLod = std::max(0.0f, d.min_lod); s.maxLod = std::clamp(d.max_lod, 0.0f, 1000.0f);
    std::copy(d.border.begin(), d.border.end(), s.border);
    return s;
}

d3d::BlendDesc convert(const BlendDesc& d) {
    const auto op = [](uint32_t v) { return d3d::BlendOp::Enum(std::clamp(v, 1u, 5u) - 1); };
    d3d::BlendDesc b;
    b.alphaToCoverage = d.alpha_to_coverage; b.independent = d.independent;
    for (size_t i = 0; i < kTargets; ++i) {
        const TargetBlend& t = d.targets[i];
        b.target[i] = {t.enable, factor(t.src), factor(t.dst), op(t.op), factor(t.src_alpha), factor(t.dst_alpha), op(t.op_alpha), uint8_t(t.write_mask & 15)};
    }
    return b;
}
d3d::DepthDesc convert(const DepthDesc& d) { return {d.depth, d.depth_write, compare(d.comparison), d.stencil, d.read_mask, d.write_mask, face(d.front), face(d.back)}; }
d3d::RasterDesc convert(const RasterDesc& d) {
    return {d.wireframe, d3d::Cull::Enum(std::clamp(d.cull, 1u, 3u) - 1), d.front_ccw, d.depth_bias, d.depth_bias_clamp, d.slope_bias, d.depth_clip, d.scissor};
}

d3d::Binding convert(const ShaderBinding& b, uint32_t set) {
    using T = d3d::BindingType;
    using D = d3d::Dim;
    d3d::Binding o;
    switch (b.kind) {
        case BindingKind::ConstantBuffer: o.type = T::ConstantBuffer; break;
        case BindingKind::ConstantBufferStorage: o.type = T::ConstantStorage; break;
        case BindingKind::Texture: o.type = T::Texture; break;
        case BindingKind::TexelBuffer: o.type = T::TexelBuffer; break;
        case BindingKind::StorageRead: o.type = T::RawBuffer; break;
        case BindingKind::Sampler: o.type = T::Sampler; break;
        case BindingKind::StorageTexture: o.type = T::StorageTexture; break;
        case BindingKind::StorageTexelBuffer: o.type = T::StorageTexelBuffer; break;
        case BindingKind::StorageBuffer: o.type = T::StorageBuffer; break;
        case BindingKind::StorageCounter: o.type = T::Counter; break;
    }
    o.slot = uint8_t(b.slot); o.set = set; o.binding = b.binding;
    static constexpr D::Enum dims[] = {D::Tex2D, D::Buffer, D::Tex1D, D::Tex2D, D::Tex2DMS, D::Tex3D, D::Cube, D::Tex1DArray, D::Tex2DArray, D::Tex2DMSArray, D::CubeArray, D::Buffer, D::Buffer};
    if (size_t(b.dim) < std::size(dims)) o.dim = dims[size_t(b.dim)];   // dxbc::ResourceDim
    o.numeric = b.type == dxbc::ReturnType::Uint ? d3d::Numeric::Uint : b.type == dxbc::ReturnType::Sint ? d3d::Numeric::Sint : d3d::Numeric::Float;
    return o;
}

d3d::Stage::Enum convert(dxbc::ShaderKind k) {
    static constexpr d3d::Stage::Enum t[] = {d3d::Stage::Pixel, d3d::Stage::Vertex, d3d::Stage::Geometry, d3d::Stage::Hull, d3d::Stage::Domain, d3d::Stage::Compute};
    return t[size_t(k)];
}
d3d::Stage::Enum convert(Stage s) { return d3d::Stage::Enum(s); }
static_assert(uint32_t(Stage::Hull) == d3d::Stage::Hull && uint32_t(Stage::Domain) == d3d::Stage::Domain && uint32_t(Stage::Compute) == d3d::Stage::Compute);

bool convert(Topology t, d3d::Topology::Enum& out) {
    const uint32_t v = uint32_t(t);
    if (v >= 1 && v <= 5) out = d3d::Topology::Enum(v - 1);
    else if (v >= 10 && v <= 13) out = d3d::Topology::Enum(v - 10 + d3d::Topology::LineListAdj);
    else return false;
    return true;
}

}  // namespace nue::d3d11x
