// Everything the device makes.
#include "nue_legacy/d3d11x/tiling.hpp"
#include "xone/context.hpp"
#include "xone/device.hpp"
#include "xone/dma.hpp"
#include "xone/session.hpp"

namespace nue::d3d11x::xone {

static HResult give(Child* object, void** out) { *out = object->guest(); return abi::S_Ok; }

// ---- resources
template <class D> static HResult make_resource(Kind kind, const char* name, const D* d, const SubresourceDataAbi* data, void** out) {
    if (!d) return abi::E_InvalidArg;
    const ResourceDesc desc = convert(*d);
    std::vector<SubresourceData> parts;
    if (data && data->data) {
        if (kind == Kind::Buffer) parts.push_back({{data->data, desc.width}, 0, 0});
        else for (uint32_t i = 0; i < subresource_count(desc); ++i) {
            const SubresourceLayout l = subresource_layout(desc, i);
            const size_t slice = size_t(data[i].row_pitch) * (l.rows - 1) + l.row_pitch;      // the last row may end where its texels do
            parts.push_back({{data[i].data, size_t(data[i].slice_pitch) * (l.depth - 1) + slice}, data[i].row_pitch, data[i].slice_pitch});
        }
    }
    if (!out) return abi::S_False;                                                             // only asks whether the description is good
    const ResourceId id = live().device.create_resource(desc, parts);
    if (!id) refused(name);
    return give(new Resource(kind, id, resolved(*d)), out);
}
// Titles reach what the GPU notes about a depth texture (HTILE: 4 bytes for 8 x 8 pixels) with a raw buffer that lies in the same ESRAM, and never write it themselves.
// Depth is not compressed here, so the only true note is "read the depth itself": it is what such a buffer holds until somebody writes it. Its content would be undefined
// for the title otherwise.
static constexpr uint32_t kMiscEsram = 0x20000, kHTileExpanded = 0xfffff30f;
static bool over_esram(const BufferDescAbi& d) { return (d.misc & kMiscEsram) && (d.misc & MiscRawViews) && d.usage == 0 && d.bind == BindShaderResource && d.bytes % 4 == 0; }

HResult DeviceObject::CreateBuffer(const BufferDescAbi* d, const SubresourceDataAbi* data, void** out) {
    static constexpr const char* kName = "ID3D11Device::CreateBuffer";
    if (d && out && over_esram(*d) && !(data && data->data)) {
        const std::vector<uint32_t> notes(d->bytes / 4, kHTileExpanded);
        const SubresourceDataAbi filled{reinterpret_cast<const std::byte*>(notes.data()), 0, 0};
        return make_resource(Kind::Buffer, kName, d, &filled, out);
    }
    return make_resource(Kind::Buffer, kName, d, data, out);
}
HResult DeviceObject::CreateTexture1D(const Texture1DDescAbi* d, const SubresourceDataAbi* data, void** out) { return make_resource(Kind::Texture1D, "ID3D11Device::CreateTexture1D", d, data, out); }
HResult DeviceObject::CreateTexture2D(const Texture2DDescAbi* d, const SubresourceDataAbi* data, void** out) { return make_resource(Kind::Texture2D, "ID3D11Device::CreateTexture2D", d, data, out); }
HResult DeviceObject::CreateTexture3D(const Texture3DDescAbi* d, const SubresourceDataAbi* data, void** out) { return make_resource(Kind::Texture3D, "ID3D11Device::CreateTexture3D", d, data, out); }

// ---- resources in the title's memory: how much of it they take follows from the description
template <class D> static HResult make_placed(Kind kind, const char* name, const D* d, uint32_t tile_mode, uint32_t pitch, void* memory, void** out) {
    if (!d || !out) return abi::E_InvalidArg;
    const ResourceDesc desc = convert(*d);
    uint64_t bytes = desc.width;
    if (kind != Kind::Buffer) {
        tiling::Layout l;
        bytes = tiling::compute(desc, tile_mode, l, pitch) ? l.size : 1;                       // 1: the renderer says what is wrong
    }
    const ResourceId id = live().device.create_placed(desc, {{static_cast<std::byte*>(memory), memory ? size_t(bytes) : 0}, tile_mode, pitch});
    if (!id) refused(name);
    return give(new Resource(kind, id, resolved(*d)), out);
}
HResult DeviceObject::CreatePlacementBuffer(const BufferDescAbi* d, void* memory, void** out) { return make_placed(Kind::Buffer, "ID3D11DeviceX::CreatePlacementBuffer", d, 0, 0, memory, out); }
HResult DeviceObject::CreatePlacementTexture1D(const Texture1DDescAbi* d, uint32_t mode, uint32_t pitch, void* memory, void** out) { return make_placed(Kind::Texture1D, "ID3D11DeviceX::CreatePlacementTexture1D", d, mode, pitch, memory, out); }
HResult DeviceObject::CreatePlacementTexture2D(const Texture2DDescAbi* d, uint32_t mode, uint32_t pitch, void* memory, void** out) { return make_placed(Kind::Texture2D, "ID3D11DeviceX::CreatePlacementTexture2D", d, mode, pitch, memory, out); }
HResult DeviceObject::CreatePlacementTexture3D(const Texture3DDescAbi* d, uint32_t mode, uint32_t pitch, void* memory, void** out) { return make_placed(Kind::Texture3D, "ID3D11DeviceX::CreatePlacementTexture3D", d, mode, pitch, memory, out); }

// ---- views
static HResult make_view(Kind kind, ViewKind view, const char* name, Resource* r, const void* d, void** out) {
    if (!r || !out) return abi::E_InvalidArg;
    Device& device = live().device;
    ViewDescAbi abi_desc{};
    ViewId id;
    const ResourceDesc* res = device.describe(r->handle());
    if (d) {
        std::memcpy(&abi_desc, d, view_desc_size(kind));
        ViewDesc v;
        if (res && convert(view, &abi_desc, *res, v)) id = device.create_view(r->handle(), v);
    } else if (res) {
        id = device.create_view(r->handle(), view);
    }
    if (const ViewDesc* v = device.describe(id)) {   // with "all of them" and "the format of the resource" resolved
        ViewDescAbi whole{};
        describe(*v, whole);
        if (d) { whole.dim = abi_desc.dim; if (abi_desc.format) whole.format = abi_desc.format; }
        abi_desc = whole;
    }
    if (!id) refused(name);
    return give(new View(kind, id, r, abi_desc), out);
}
HResult DeviceObject::CreateShaderResourceView(Resource* r, const void* d, void** out) { return make_view(Kind::ShaderResourceView, ViewKind::ShaderResource, "ID3D11Device::CreateShaderResourceView", r, d, out); }
HResult DeviceObject::CreateUnorderedAccessView(Resource* r, const void* d, void** out) { return make_view(Kind::UnorderedAccessView, ViewKind::UnorderedAccess, "ID3D11Device::CreateUnorderedAccessView", r, d, out); }
HResult DeviceObject::CreateRenderTargetView(Resource* r, const void* d, void** out) { return make_view(Kind::RenderTargetView, ViewKind::RenderTarget, "ID3D11Device::CreateRenderTargetView", r, d, out); }
HResult DeviceObject::CreateDepthStencilView(Resource* r, const void* d, void** out) { return make_view(Kind::DepthStencilView, ViewKind::DepthStencil, "ID3D11Device::CreateDepthStencilView", r, d, out); }

// ---- shaders and what goes with them
static HResult make_shader(Kind kind, const char* name, const void* code, uint64_t size, void** out) {
    if (!code) return abi::E_InvalidArg;
    if (!out) return abi::S_False;
    const ShaderId id = live().device.create_shader({static_cast<const std::byte*>(code), size_t(size)});
    if (!id) refused(name);
    return give(new Shader(kind, id), out);
}
HResult DeviceObject::CreateVertexShader(const void* c, uint64_t n, void*, void** out) { return make_shader(Kind::VertexShader, "ID3D11Device::CreateVertexShader", c, n, out); }
HResult DeviceObject::CreateHullShader(const void* c, uint64_t n, void*, void** out) { return make_shader(Kind::HullShader, "ID3D11Device::CreateHullShader", c, n, out); }
HResult DeviceObject::CreateDomainShader(const void* c, uint64_t n, void*, void** out) { return make_shader(Kind::DomainShader, "ID3D11Device::CreateDomainShader", c, n, out); }
HResult DeviceObject::CreateGeometryShader(const void* c, uint64_t n, void*, void** out) { return make_shader(Kind::GeometryShader, "ID3D11Device::CreateGeometryShader", c, n, out); }
HResult DeviceObject::CreatePixelShader(const void* c, uint64_t n, void*, void** out) { return make_shader(Kind::PixelShader, "ID3D11Device::CreatePixelShader", c, n, out); }
HResult DeviceObject::CreateComputeShader(const void* c, uint64_t n, void*, void** out) { return make_shader(Kind::ComputeShader, "ID3D11Device::CreateComputeShader", c, n, out); }

HResult DeviceObject::CreateInputLayout(const InputElementAbi* e, uint32_t count, const void* code, uint64_t size, void** out) {
    if ((!e && count) || !code || !out) return abi::E_InvalidArg;
    std::vector<InputElement> elements;
    for (uint32_t i = 0; i < count; ++i) elements.push_back({e[i].semantic, e[i].index, Format(e[i].format), e[i].slot, e[i].offset, e[i].per_instance != 0, e[i].step});
    const LayoutId id = live().device.create_layout(elements, {static_cast<const std::byte*>(code), size_t(size)});
    if (!id) refused("ID3D11Device::CreateInputLayout");
    return give(new InputLayout(id), out);
}

// ---- states
template <class S, class D, class Make> static HResult make_state(const char* name, const D* d, void** out, Make&& make) {
    if (!d || !out) return abi::E_InvalidArg;
    const auto id = make(convert(*d));
    if (!id) refused(name);
    return give(new S(id, resolved(*d)), out);
}
HResult DeviceObject::CreateBlendState(const BlendDescAbi* d, void** out) { return make_state<BlendState>("ID3D11Device::CreateBlendState", d, out, [](const BlendDesc& x) { return live().device.create_blend(x); }); }
HResult DeviceObject::CreateDepthStencilState(const DepthDescAbi* d, void** out) { return make_state<DepthState>("ID3D11Device::CreateDepthStencilState", d, out, [](const DepthDesc& x) { return live().device.create_depth(x); }); }
HResult DeviceObject::CreateRasterizerState(const RasterDescAbi* d, void** out) { return make_state<RasterState>("ID3D11Device::CreateRasterizerState", d, out, [](const RasterDesc& x) { return live().device.create_raster(x); }); }

HResult DeviceObject::CreateSamplerState(const SamplerDescAbi* d, void** out) {
    if (!d || !out) return abi::E_InvalidArg;
    const SamplerDesc s = convert(*d);
    const SamplerId id = live().device.create_sampler(s);
    if (!id) refused("ID3D11Device::CreateSamplerState");
    return give(new Sampler(id, *d, encode(s)), out);
}
HResult DeviceObject::CreateSamplerStateX(const RawSampler* raw, void** out) {
    if (!raw || !out) return abi::E_InvalidArg;
    const SamplerDesc s = decode(*raw);
    const SamplerId id = live().device.create_sampler(s);
    if (!id) refused("ID3D11DeviceX::CreateSamplerStateX");
    const SamplerDescAbi d{s.filter, s.address_u, s.address_v, s.address_w, s.mip_bias, s.max_anisotropy, uint32_t(s.comparison), {s.border[0], s.border[1], s.border[2], s.border[3]}, s.min_lod, s.max_lod};
    return give(new Sampler(id, d, *raw), out);
}

HResult DeviceObject::CreateQuery(const QueryDescAbi* d, void** out) {
    if (!d || !out) return abi::E_InvalidArg;
    const QueryId id = live().device.create_query(QueryType(d->type));
    if (!id) refused("ID3D11Device::CreateQuery");
    return give(new Query(id, *d), out);
}

// ---- contexts
// A list goes on from the state of the context that runs it: titles set targets, viewports, states and shared resources once and run hundreds of lists, and a list
// that wants defaults begins with ClearState. With this flag (seen as 0xa0000 and 0x60000) the targets set in the list are 1 x 1 textures of the right formats, and
// the caller's are the ones to draw to. What 0x40000 and 0x80000 say is not known.
static constexpr uint32_t kStandInTargets = 0x20000;
HResult DeviceObject::CreateDeferredContext(uint32_t flags, void** out) {
    if (!out) return abi::E_InvalidArg;
    *out = (new ContextObject(live().device.create_deferred({.continues = true, .own_targets = !(flags & kStandInTargets)})))->guest();
    return abi::S_Ok;
}
HResult DeviceObject::CreateDmaEngineContext(const void*, void** out) {
    if (!out) return abi::E_InvalidArg;
    *out = make_dma_context();
    return abi::S_Ok;
}

}  // namespace nue::d3d11x::xone
