#include "xone/abi.hpp"
#include <algorithm>
#include <cmath>

namespace nue::d3d11x::xone {

// The console adds flags about ESRAM and tiles; here that memory is ordinary memory, so only the flags of the PC matter.
static constexpr uint32_t kMisc = MiscGenerateMips | MiscTextureCube | MiscDrawIndirect | MiscRawViews | MiscStructured, kBind = 0xff;

static ResourceDesc common(uint32_t usage, uint32_t bind, uint32_t cpu, uint32_t misc) {
    ResourceDesc r;
    r.usage = usage <= 3 ? Usage(usage) : Usage::Default;
    r.bind = bind & kBind; r.cpu_access = cpu & 0x30000; r.misc = misc & kMisc;
    return r;
}
ResourceDesc convert(const BufferDescAbi& d) {
    ResourceDesc r = common(d.usage, d.bind, d.cpu, d.misc);
    r.width = d.bytes; r.stride = d.stride;
    return r;
}
ResourceDesc convert(const Texture1DDescAbi& d) {
    ResourceDesc r = common(d.usage, d.bind, d.cpu, d.misc);
    r.kind = ResourceKind::Texture1D; r.width = d.width; r.mips = d.mips; r.layers = d.layers; r.format = Format(d.format);
    return r;
}
ResourceDesc convert(const Texture2DDescAbi& d) {
    ResourceDesc r = common(d.usage, d.bind, d.cpu, d.misc);
    r.kind = ResourceKind::Texture2D; r.width = d.width; r.height = d.height; r.mips = d.mips; r.layers = d.layers; r.format = Format(d.format); r.samples = std::max(1u, d.samples);
    return r;
}
ResourceDesc convert(const Texture3DDescAbi& d) {
    ResourceDesc r = common(d.usage, d.bind, d.cpu, d.misc);
    r.kind = ResourceKind::Texture3D; r.width = d.width; r.height = d.height; r.depth = d.depth; r.mips = d.mips; r.format = Format(d.format);
    return r;
}

BufferDescAbi resolved(BufferDescAbi d) { return d; }
Texture1DDescAbi resolved(Texture1DDescAbi d) { d.mips = mip_count(convert(d)); d.layers = std::max(1u, d.layers); return d; }
Texture2DDescAbi resolved(Texture2DDescAbi d) { d.mips = mip_count(convert(d)); d.layers = std::max(1u, d.layers); d.samples = std::max(1u, d.samples); return d; }
Texture3DDescAbi resolved(Texture3DDescAbi d) { d.mips = mip_count(convert(d)); return d; }
BlendDescAbi resolved(BlendDescAbi d) {
    if (!d.independent) std::fill(d.targets + 1, d.targets + 8, d.targets[0]);
    return d;
}

// D3D11_*_VIEW_DIMENSION: the three lists number most dimensions alike; depth views have no buffers and no volumes, and count from 1.
bool convert(ViewKind kind, const void* desc, const ResourceDesc& res, ViewDesc& v) {
    v = {};
    v.kind = kind;
    const auto mip = [&](const uint32_t* a) { v.first_mip = a[0]; v.mips = 1; };
    const auto range = [&](uint32_t first, uint32_t count) { v.first_layer = first; v.layers = count; };
    if (kind == ViewKind::DepthStencil) {
        const DepthViewDescAbi& d = *static_cast<const DepthViewDescAbi*>(desc);
        v.format = Format(d.format);
        v.flags = (d.flags & 1 ? uint32_t(ViewReadOnlyDepth) : 0u) | (d.flags & 2 ? uint32_t(ViewReadOnlyStencil) : 0u);
        switch (d.dim) {
            case 1: v.dim = ViewDim::Texture1D; mip(d.a); return true;
            case 2: v.dim = ViewDim::Texture1DArray; mip(d.a); range(d.a[1], d.a[2]); return true;
            case 3: v.dim = ViewDim::Texture2D; mip(d.a); return true;
            case 4: v.dim = ViewDim::Texture2DArray; mip(d.a); range(d.a[1], d.a[2]); return true;
            case 5: v.dim = ViewDim::Texture2DMS; return true;
            case 6: v.dim = ViewDim::Texture2DMSArray; range(d.a[0], d.a[1]); return true;
            default: return false;
        }
    }
    const ViewDescAbi& d = *static_cast<const ViewDescAbi*>(desc);
    v.format = Format(d.format);
    const bool srv = kind == ViewKind::ShaderResource;
    const auto mips = [&](const uint32_t* a) { if (srv) { v.first_mip = a[0]; v.mips = a[1]; } else mip(a); };
    const uint32_t* rest = d.a + (srv ? 2 : 1);   // after the mips
    switch (d.dim) {
        case 1: case 11:
            v.dim = ViewDim::Buffer; v.first_element = d.a[0]; v.elements = d.a[1];
            if (d.dim == 11 || kind == ViewKind::UnorderedAccess) v.flags = d.a[2] & 7;   // raw, append, counter
            if ((v.flags & ViewRaw) || (res.misc & MiscStructured)) v.format = Format::Unknown;   // raw views name a typeless format
            return true;
        case 2: v.dim = ViewDim::Texture1D; mips(d.a); return true;
        case 3: v.dim = ViewDim::Texture1DArray; mips(d.a); range(rest[0], rest[1]); return true;
        case 4: v.dim = ViewDim::Texture2D; mips(d.a); return true;
        case 5: v.dim = ViewDim::Texture2DArray; mips(d.a); range(rest[0], rest[1]); return true;
        case 6: v.dim = ViewDim::Texture2DMS; return true;
        case 7: v.dim = ViewDim::Texture2DMSArray; range(d.a[0], d.a[1]); return true;
        case 8: v.dim = ViewDim::Texture3D; mips(d.a); if (!srv) range(d.a[1], d.a[2]); return true;
        case 9: v.dim = ViewDim::Cube; mips(d.a); return srv;
        case 10: v.dim = ViewDim::CubeArray; mips(d.a); range(d.a[2], d.a[3] == kAll ? kAll : d.a[3] * 6); return srv;
        default: return false;
    }
}

void describe(const ViewDesc& v, ViewDescAbi& o) {
    o = {};
    o.format = uint32_t(v.format);
    const bool depth = v.kind == ViewKind::DepthStencil, srv = v.kind == ViewKind::ShaderResource;
    uint32_t* a = o.a;
    if (depth) *a++ = (v.flags & ViewReadOnlyDepth ? 1 : 0) | (v.flags & ViewReadOnlyStencil ? 2 : 0);
    const auto put = [&](uint32_t dim, bool mips, bool range) {
        o.dim = dim - (depth ? 1 : 0);
        if (mips) { *a++ = v.first_mip; if (srv) *a++ = v.mips; }
        if (range) { *a++ = v.first_layer; *a++ = v.layers; }
    };
    switch (v.dim) {
        case ViewDim::Buffer: o.dim = v.flags && srv ? 11 : 1; a[0] = v.first_element; a[1] = v.elements; if (o.dim == 11 || v.kind == ViewKind::UnorderedAccess) a[2] = v.flags; break;
        case ViewDim::Texture1D: put(2, true, false); break;
        case ViewDim::Texture1DArray: put(3, true, true); break;
        case ViewDim::Texture2D: put(4, true, false); break;
        case ViewDim::Texture2DArray: put(5, true, true); break;
        case ViewDim::Texture2DMS: put(6, false, false); break;
        case ViewDim::Texture2DMSArray: put(7, false, true); break;
        case ViewDim::Texture3D: put(8, true, !srv); break;
        case ViewDim::Cube: put(9, true, false); break;
        case ViewDim::CubeArray: put(10, true, true); a[-1] /= 6; break;
    }
}

BlendDesc convert(const BlendDescAbi& d) {
    BlendDesc b;
    b.alpha_to_coverage = d.alpha_to_coverage; b.independent = d.independent;
    for (uint32_t i = 0; i < 8; ++i) { const TargetBlendAbi& t = d.targets[i]; b.targets[i] = {t.enable != 0, t.src, t.dst, t.op, t.src_alpha, t.dst_alpha, t.op_alpha, t.mask}; }
    return b;
}
DepthDesc convert(const DepthDescAbi& d) {
    const auto face = [](const StencilFaceAbi& f) { return StencilFace{f.fail, f.depth_fail, f.pass, Comparison(f.comparison)}; };
    return {d.depth != 0, d.write != 0, Comparison(d.comparison), d.stencil != 0, d.read_mask, d.write_mask, face(d.front), face(d.back)};
}
RasterDesc convert(const RasterDescAbi& d) {
    return {d.fill == 2, d.cull, d.front_ccw != 0, d.bias, d.bias_clamp, d.slope_bias, d.clip != 0, d.scissor != 0, d.multisample != 0, d.line_aa != 0};
}
SamplerDesc convert(const SamplerDescAbi& d) {
    return {d.filter, d.u, d.v, d.w, d.mip_bias, d.anisotropy, Comparison(d.comparison), {d.border[0], d.border[1], d.border[2], d.border[3]}, d.min_lod, d.max_lod};
}

// ---- samplers as the GPU has them
//   word 0: clamp x 0-2, y 3-5, z 6-8; max anisotropy (log2) 9-11; depth comparison 12-14
//   word 1: min LOD 0-11, max LOD 12-23, both 4.8
//   word 2: LOD bias 0-13, signed 5.8; filters 20-21 magnify, 22-23 minify (0 point, 1 linear, +2 anisotropic), 26-27 between mips (0 none, 1 point, 2 linear)
//   word 3: border colour 30-31 (0 transparent black, 1 opaque black, 2 opaque white, 3 from a table)
static constexpr uint32_t kClamp[6] = {0, 0, 1, 2, 6, 3};                 // D3D11_TEXTURE_ADDRESS_MODE -> SQ_TEX_CLAMP
static uint32_t fixed(float v, float low, float high, float scale) { return uint32_t(int32_t(std::lround(std::clamp(v, low, high) * scale))); }

RawSampler encode(const SamplerDesc& d) {
    const bool aniso = d.filter & 0x40, compare = d.filter & 0x80;
    const auto clamp = [](uint32_t m) { return kClamp[m < 6 ? m : 3]; };
    uint32_t ratio = 0;
    while (ratio < 4 && (2u << ratio) <= d.max_anisotropy) ++ratio;
    RawSampler r{};
    r.word[0] = clamp(d.address_u) | clamp(d.address_v) << 3 | clamp(d.address_w) << 6 | (aniso ? ratio << 9 : 0) | (compare ? uint32_t(d.comparison) - 1 : 0) << 12;
    r.word[1] = fixed(d.min_lod, 0, 15.99609375f, 256) | fixed(d.max_lod, 0, 15.99609375f, 256) << 12;
    const uint32_t more = aniso ? 2 : 0;
    r.word[2] = (fixed(d.mip_bias, -16, 15.99609375f, 256) & 0x3fff) | ((d.filter >> 2 & 1) + more) << 20 | ((d.filter >> 4 & 1) + more) << 22 | (1 + (d.filter & 1)) << 26;
    const bool black = d.border[0] == 0 && d.border[1] == 0 && d.border[2] == 0;
    r.word[3] = (black ? (d.border[3] == 0 ? 0u : 1u) : 2u) << 30;
    return r;
}
SamplerDesc decode(const RawSampler& r) {
    static constexpr uint32_t kAddress[8] = {1, 2, 3, 5, 3, 5, 4, 5};
    SamplerDesc d;
    d.address_u = kAddress[r.word[0] & 7]; d.address_v = kAddress[r.word[0] >> 3 & 7]; d.address_w = kAddress[r.word[0] >> 6 & 7];
    d.max_anisotropy = 1u << std::min(4u, r.word[0] >> 9 & 7);
    const uint32_t compare = r.word[0] >> 12 & 7, magnify = r.word[2] >> 20 & 3, minify = r.word[2] >> 22 & 3, mips = r.word[2] >> 26 & 3;
    d.filter = (magnify | minify) & 2 ? 0x55 : (minify & 1) << 4 | (magnify & 1) << 2 | (mips == 2);
    if (compare) d.filter |= 0x80;
    d.comparison = Comparison(compare + 1);
    d.min_lod = float(r.word[1] & 0xfff) / 256; d.max_lod = float(r.word[1] >> 12 & 0xfff) / 256;
    if (mips == 0) d.max_lod = d.min_lod;
    d.mip_bias = float(int32_t(r.word[2] << 18) >> 18) / 256;
    const uint32_t border = r.word[3] >> 30;
    const float c = border == 2 ? 1.0f : 0.0f;
    d.border = {c, c, c, border == 0 ? 0.0f : 1.0f};
    return d;
}

}  // namespace nue::d3d11x::xone
