#include "draw/d3d11_gpu.hpp"
#include <d3d11_1.h>
#include <algorithm>
#include <map>
#include <wrl/client.h>

namespace d3d11x_test {
using namespace nue::d3d11x;
using Microsoft::WRL::ComPtr;

namespace {
struct Shader { dxbc::Shader parsed; std::vector<std::byte> dxbc; ComPtr<ID3D11DeviceChild> object; };

class D3D11Gpu final : public Gpu {
public:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11DeviceContext1> context1;

    GpuCaps caps() const override { GpuCaps c; c.geometry_shader = true; return c; }

    bool create_resource(ResourceId id, const ResourceDesc& d, std::span<const SubresourceData> data) override {
        std::vector<D3D11_SUBRESOURCE_DATA> init;
        for (const SubresourceData& s : data) init.push_back({s.bytes.data(), s.row_pitch, s.slice_pitch});
        const D3D11_SUBRESOURCE_DATA* p = init.empty() ? nullptr : init.data();
        const D3D11_USAGE usage = D3D11_USAGE(d.usage);
        const UINT cpu = d.usage == Usage::Staging ? D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE : d.usage == Usage::Dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
        const DXGI_FORMAT f = DXGI_FORMAT(d.format);
        switch (d.kind) {
            case ResourceKind::Buffer: { const D3D11_BUFFER_DESC b{d.width, usage, d.bind, cpu, d.misc, d.stride}; ComPtr<ID3D11Buffer> r; device->CreateBuffer(&b, p, &r); return keep(resources_, id.id, r); }
            case ResourceKind::Texture1D: { const D3D11_TEXTURE1D_DESC t{d.width, d.mips, d.layers, f, usage, d.bind, cpu, d.misc}; ComPtr<ID3D11Texture1D> r; device->CreateTexture1D(&t, p, &r); return keep(resources_, id.id, r); }
            case ResourceKind::Texture2D: {
                const D3D11_TEXTURE2D_DESC t{d.width, d.height, d.mips, d.layers, f, {d.samples, 0}, usage, d.bind, cpu, d.misc};
                ComPtr<ID3D11Texture2D> r; device->CreateTexture2D(&t, p, &r); return keep(resources_, id.id, r);
            }
            default: { const D3D11_TEXTURE3D_DESC t{d.width, d.height, d.depth, d.mips, f, usage, d.bind, cpu, d.misc}; ComPtr<ID3D11Texture3D> r; device->CreateTexture3D(&t, p, &r); return keep(resources_, id.id, r); }
        }
    }
    bool create_view(ViewId id, ResourceId rid, const ViewDesc& v) override {
        ID3D11Resource* r = res(rid);
        const DXGI_FORMAT f = DXGI_FORMAT(v.flags & ViewRaw ? uint32_t(DXGI_FORMAT_R32_TYPELESS) : uint32_t(v.format));
        const bool array = v.dim == ViewDim::Texture2DArray || v.dim == ViewDim::Texture2DMSArray;
        if (v.kind == ViewKind::ShaderResource) {
            D3D11_SHADER_RESOURCE_VIEW_DESC d{};
            d.Format = f;
            switch (v.dim) {
                case ViewDim::Buffer: d.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; d.BufferEx = {v.first_element, v.elements, v.flags & ViewRaw ? UINT(D3D11_BUFFEREX_SRV_FLAG_RAW) : 0}; break;
                case ViewDim::Texture1D: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1D; d.Texture1D = {v.first_mip, v.mips}; break;
                case ViewDim::Texture1DArray: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1DARRAY; d.Texture1DArray = {v.first_mip, v.mips, v.first_layer, v.layers}; break;
                case ViewDim::Texture2D: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; d.Texture2D = {v.first_mip, v.mips}; break;
                case ViewDim::Texture2DArray: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {v.first_mip, v.mips, v.first_layer, v.layers}; break;
                case ViewDim::Texture2DMS: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS; break;
                case ViewDim::Texture2DMSArray: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY; d.Texture2DMSArray = {v.first_layer, v.layers}; break;
                case ViewDim::Texture3D: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D; d.Texture3D = {v.first_mip, v.mips}; break;
                case ViewDim::Cube: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; d.TextureCube = {v.first_mip, v.mips}; break;
                case ViewDim::CubeArray: d.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY; d.TextureCubeArray = {v.first_mip, v.mips, v.first_layer, v.layers / 6}; break;
            }
            ComPtr<ID3D11ShaderResourceView> o; device->CreateShaderResourceView(r, &d, &o); return keep(views_, id.id, o);
        }
        if (v.kind == ViewKind::UnorderedAccess) {
            D3D11_UNORDERED_ACCESS_VIEW_DESC d{};
            d.Format = f;
            if (v.dim == ViewDim::Buffer) { d.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; d.Buffer = {v.first_element, v.elements, v.flags & 7}; }   // RAW 1, APPEND 2, COUNTER 4
            else if (v.dim == ViewDim::Texture3D) { d.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE3D; d.Texture3D = {v.first_mip, v.first_layer, v.layers}; }
            else if (array) { d.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {v.first_mip, v.first_layer, v.layers}; }
            else { d.ViewDimension = D3D11_UAV_DIMENSION_TEXTURE2D; d.Texture2D = {v.first_mip}; }
            counters_.erase(id.id);
            ComPtr<ID3D11UnorderedAccessView> o; device->CreateUnorderedAccessView(r, &d, &o); return keep(views_, id.id, o);
        }
        if (v.kind == ViewKind::RenderTarget) {
            D3D11_RENDER_TARGET_VIEW_DESC d{};
            d.Format = f;
            if (v.dim == ViewDim::Texture2DMS) d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMS;
            else if (v.dim == ViewDim::Texture3D) { d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE3D; d.Texture3D = {v.first_mip, v.first_layer, v.layers}; }
            else if (array) { d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {v.first_mip, v.first_layer, v.layers}; }
            else { d.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D; d.Texture2D = {v.first_mip}; }
            ComPtr<ID3D11RenderTargetView> o; device->CreateRenderTargetView(r, &d, &o); return keep(views_, id.id, o);
        }
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};
        d.Format = f; d.Flags = (v.flags & ViewReadOnlyDepth ? 1u : 0u) | (v.flags & ViewReadOnlyStencil ? 2u : 0u);
        if (v.dim == ViewDim::Texture2DMS) d.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMS;
        else if (array) { d.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY; d.Texture2DArray = {v.first_mip, v.first_layer, v.layers}; }
        else { d.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D; d.Texture2D = {v.first_mip}; }
        ComPtr<ID3D11DepthStencilView> o; device->CreateDepthStencilView(r, &d, &o); return keep(views_, id.id, o);
    }
    bool create_sampler(SamplerId id, const SamplerDesc& s) override {
        const D3D11_SAMPLER_DESC d{D3D11_FILTER(s.filter), D3D11_TEXTURE_ADDRESS_MODE(s.address_u), D3D11_TEXTURE_ADDRESS_MODE(s.address_v), D3D11_TEXTURE_ADDRESS_MODE(s.address_w), s.mip_bias,
                                   s.max_anisotropy, D3D11_COMPARISON_FUNC(s.comparison), {s.border[0], s.border[1], s.border[2], s.border[3]}, s.min_lod, s.max_lod};
        ComPtr<ID3D11SamplerState> o; device->CreateSamplerState(&d, &o); return keep(states_, key(ObjectKind::Sampler, id.id), o);
    }
    bool create_blend(BlendId id, const BlendDesc& b) override {
        D3D11_BLEND_DESC d{b.alpha_to_coverage, b.independent, {}};
        for (size_t i = 0; i < kTargets; ++i) {
            const TargetBlend& t = b.targets[i];
            d.RenderTarget[i] = {t.enable, D3D11_BLEND(t.src), D3D11_BLEND(t.dst), D3D11_BLEND_OP(t.op), D3D11_BLEND(t.src_alpha), D3D11_BLEND(t.dst_alpha), D3D11_BLEND_OP(t.op_alpha), UINT8(t.write_mask)};
        }
        ComPtr<ID3D11BlendState> o; device->CreateBlendState(&d, &o); return keep(states_, key(ObjectKind::Blend, id.id), o);
    }
    bool create_depth(DepthId id, const DepthDesc& s) override {
        const auto face = [](const StencilFace& f) { return D3D11_DEPTH_STENCILOP_DESC{D3D11_STENCIL_OP(f.fail), D3D11_STENCIL_OP(f.depth_fail), D3D11_STENCIL_OP(f.pass), D3D11_COMPARISON_FUNC(f.comparison)}; };
        const D3D11_DEPTH_STENCIL_DESC d{s.depth, s.depth_write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO, D3D11_COMPARISON_FUNC(s.comparison), s.stencil, s.read_mask, s.write_mask, face(s.front), face(s.back)};
        ComPtr<ID3D11DepthStencilState> o; device->CreateDepthStencilState(&d, &o); return keep(states_, key(ObjectKind::Depth, id.id), o);
    }
    bool create_raster(RasterId id, const RasterDesc& r) override {
        const D3D11_RASTERIZER_DESC d{r.wireframe ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID, D3D11_CULL_MODE(r.cull), r.front_ccw, r.depth_bias, r.depth_bias_clamp, r.slope_bias, r.depth_clip, r.scissor, r.multisample, r.line_aa};
        ComPtr<ID3D11RasterizerState> o; device->CreateRasterizerState(&d, &o); return keep(states_, key(ObjectKind::Raster, id.id), o);
    }
    bool create_layout(LayoutId id, std::span<const Attribute> a) override {   // made with the shader at the first draw
        forget([&](const auto& k) { return k.first == id.id; });
        layouts_[id.id].assign(a.begin(), a.end());
        return true;
    }
    bool create_shader(ShaderId id, const TranslatedShader& s, std::span<const std::byte> dxbc) override {
        Shader n;
        n.dxbc.assign(dxbc.begin(), dxbc.begin() + ptrdiff_t(dxbc::container_size(dxbc)));
        dxbc::parse(dxbc, n.parsed);
        const void* p = n.dxbc.data();
        const size_t size = n.dxbc.size();
        switch (s.kind) {
            case dxbc::ShaderKind::Vertex: { ComPtr<ID3D11VertexShader> o; device->CreateVertexShader(p, size, nullptr, &o); n.object = o; break; }
            case dxbc::ShaderKind::Pixel: { ComPtr<ID3D11PixelShader> o; device->CreatePixelShader(p, size, nullptr, &o); n.object = o; break; }
            case dxbc::ShaderKind::Geometry: { ComPtr<ID3D11GeometryShader> o; device->CreateGeometryShader(p, size, nullptr, &o); n.object = o; break; }
            case dxbc::ShaderKind::Compute: { ComPtr<ID3D11ComputeShader> o; device->CreateComputeShader(p, size, nullptr, &o); n.object = o; break; }
            default: return false;
        }
        if (!n.object) return false;
        forget([&](const auto& k) { return k.second == id.id; });
        shaders_[id.id] = std::move(n);
        return true;
    }
    bool create_query(QueryId id, QueryType t) override { const D3D11_QUERY_DESC d{D3D11_QUERY(t), 0}; ComPtr<ID3D11Query> o; device->CreateQuery(&d, &o); return keep(states_, key(ObjectKind::Query, id.id), o); }
    void destroy(ObjectKind::Value kind, uint32_t id) override {
        if (kind == ObjectKind::Resource) resources_.erase(id);
        else if (kind == ObjectKind::View) views_.erase(id);
        else if (kind == ObjectKind::Shader) shaders_.erase(id);
        else if (kind == ObjectKind::Layout) layouts_.erase(id);
        else states_.erase(key(kind, id));
    }

    void draw(const PipelineState& s, uint32_t, const DrawArgs& a) override {
        apply(s);
        if (a.indexed) context->DrawIndexedInstanced(a.count, a.instances, a.first, a.base_vertex, a.first_instance);
        else context->DrawInstanced(a.count, a.instances, a.first, a.first_instance);
        context->ClearState();
    }
    void draw_indirect(const PipelineState& s, uint32_t, ResourceId r, uint32_t offset, bool indexed) override {
        apply(s);
        if (indexed) context->DrawIndexedInstancedIndirect(buf(r), offset); else context->DrawInstancedIndirect(buf(r), offset);
        context->ClearState();
    }
    void dispatch(const PipelineState& s, uint32_t, uint32_t x, uint32_t y, uint32_t z) override { apply_compute(s); context->Dispatch(x, y, z); context->ClearState(); }
    void dispatch_indirect(const PipelineState& s, uint32_t, ResourceId r, uint32_t offset) override { apply_compute(s); context->DispatchIndirect(buf(r), offset); context->ClearState(); }
    void clear_color(ViewId v, const std::array<float, 4>& c) override { context->ClearRenderTargetView(view<ID3D11RenderTargetView>(v), c.data()); }
    void clear_storage(ViewId v, const std::array<uint32_t, 4>& c, bool f) override {
        if (f) context->ClearUnorderedAccessViewFloat(view<ID3D11UnorderedAccessView>(v), reinterpret_cast<const float*>(c.data()));
        else context->ClearUnorderedAccessViewUint(view<ID3D11UnorderedAccessView>(v), c.data());
    }
    void clear_depth(ViewId v, uint32_t flags, float d, uint8_t s) override { context->ClearDepthStencilView(view<ID3D11DepthStencilView>(v), flags, d, s); }

    Mapped map(ResourceId r, uint32_t sub, MapType t, bool no_wait) override {
        D3D11_MAPPED_SUBRESOURCE m{};
        if (FAILED(context->Map(res(r), sub, D3D11_MAP(t), no_wait ? D3D11_MAP_FLAG_DO_NOT_WAIT : 0, &m))) return {};
        D3D11_RESOURCE_DIMENSION dim;
        res(r)->GetType(&dim);
        size_t size = 0;
        if (dim == D3D11_RESOURCE_DIMENSION_BUFFER) { D3D11_BUFFER_DESC d; buf(r)->GetDesc(&d); size = d.ByteWidth; }
        else size = size_t(m.DepthPitch);   // 2D; enough for the tests
        return {{static_cast<std::byte*>(m.pData), size}, m.RowPitch, m.DepthPitch};
    }
    void unmap(ResourceId r, uint32_t sub) override { context->Unmap(res(r), sub); }
    void update(ResourceId r, uint32_t sub, const Box* b, const SubresourceData& d) override { context->UpdateSubresource(res(r), sub, box(b), d.bytes.data(), d.row_pitch, d.slice_pitch); }
    void copy_resource(ResourceId d, ResourceId s) override { context->CopyResource(res(d), res(s)); }
    void copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* b) override { context->CopySubresourceRegion(res(d), ds, x, y, z, res(s), ss, box(b)); }
    void copy_counter(ResourceId d, uint32_t offset, ViewId v) override { context->CopyStructureCount(buf(d), offset, view<ID3D11UnorderedAccessView>(v)); }
    void set_counter(ViewId v, uint32_t n) override { counters_[v.id] = n; }
    void resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) override { context->ResolveSubresource(res(d), ds, res(s), ss, DXGI_FORMAT(f)); }
    void generate_mips(ViewId v) override { context->GenerateMips(view<ID3D11ShaderResourceView>(v)); }
    void begin_query(QueryId q) override { context->Begin(state<ID3D11Query>(ObjectKind::Query, q.id)); }
    void end_query(QueryId q) override { context->End(state<ID3D11Query>(ObjectKind::Query, q.id)); }
    bool query_result(QueryId q, std::span<std::byte> out) override { return context->GetData(state<ID3D11Query>(ObjectKind::Query, q.id), out.data(), UINT(out.size()), 0) == S_OK; }
    uint64_t insert_fence() override { return ++fence_; }
    bool fence_done(uint64_t) override { return true; }
    void wait_fence(uint64_t) override {}
    void write_when_done(void* where, uint64_t value, uint32_t bytes) override { std::memcpy(where, &value, bytes); }
    void flush() override { context->Flush(); }
    void present(ResourceId, uint32_t) override { context->Flush(); }

private:
    static uint64_t key(ObjectKind::Value k, uint32_t id) { return uint64_t(k) << 32 | id; }
    template <class M, class K, class T> static bool keep(M& m, K id, const ComPtr<T>& o) { if (o) m[id] = o; return o != nullptr; }
    ID3D11Resource* res(ResourceId r) const { const auto i = resources_.find(r.id); return i == resources_.end() ? nullptr : i->second.Get(); }
    ID3D11Buffer* buf(ResourceId r) const { return static_cast<ID3D11Buffer*>(res(r)); }
    template <class T> T* view(ViewId v) const { const auto i = views_.find(v.id); return i == views_.end() ? nullptr : static_cast<T*>(i->second.Get()); }
    template <class T> T* state(ObjectKind::Value k, uint32_t id) const { const auto i = states_.find(key(k, id)); return i == states_.end() ? nullptr : static_cast<T*>(i->second.Get()); }
    template <class T> T* shader(const PipelineState& s, Stage st) const { const auto i = shaders_.find(s.stage(st).shader.id); return i == shaders_.end() ? nullptr : static_cast<T*>(i->second.object.Get()); }
    static const D3D11_BOX* box(const Box* b) { static_assert(sizeof(Box) == sizeof(D3D11_BOX)); return reinterpret_cast<const D3D11_BOX*>(b); }

    struct Tables {
        ID3D11Buffer* cb[kConstantBuffers]; UINT first[kConstantBuffers], count[kConstantBuffers];
        ID3D11ShaderResourceView* srv[kResources]; ID3D11SamplerState* samplers[kSamplers];
    };
    Tables tables(const StageState& s) const {
        Tables t;
        for (uint32_t i = 0; i < kConstantBuffers; ++i) { t.cb[i] = buf(s.constants[i].buffer); t.first[i] = s.constants[i].first; t.count[i] = std::min(4096u, (s.constants[i].count + 15) / 16 * 16); }
        for (uint32_t i = 0; i < kResources; ++i) t.srv[i] = view<ID3D11ShaderResourceView>(s.resources[i]);
        for (uint32_t i = 0; i < kSamplers; ++i) t.samplers[i] = state<ID3D11SamplerState>(ObjectKind::Sampler, s.samplers[i].id);
        return t;
    }
    // Ids are used again, also by the next Device on the same renderer.
    template <class F> void forget(F which) { std::erase_if(made_, [&](const auto& m) { return which(m.first); }); }
    ID3D11InputLayout* layout(const PipelineState& s) {
        const auto a = layouts_.find(s.layout.id);
        const auto vs = shaders_.find(s.stage(Stage::Vertex).shader.id);
        if (a == layouts_.end() || vs == shaders_.end() || a->second.empty()) return nullptr;
        ComPtr<ID3D11InputLayout>& o = made_[{s.layout.id, s.stage(Stage::Vertex).shader.id}];
        if (!o) {
            std::vector<D3D11_INPUT_ELEMENT_DESC> e;
            for (const Attribute& x : a->second) for (const dxbc::SignatureElement& i : vs->second.parsed.inputs) {
                if (i.reg == x.location && !i.system_value) e.push_back({i.semantic.c_str(), i.semantic_index, DXGI_FORMAT(x.format), x.slot, x.offset, x.per_instance ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, x.step});
            }
            device->CreateInputLayout(e.data(), UINT(e.size()), vs->second.dxbc.data(), vs->second.dxbc.size(), &o);
        }
        return o.Get();
    }
    void apply(const PipelineState& s) {
        const Tables v = tables(s.stage(Stage::Vertex)), g = tables(s.stage(Stage::Geometry)), p = tables(s.stage(Stage::Pixel));
        context1->VSSetConstantBuffers1(0, kConstantBuffers, v.cb, v.first, v.count); context->VSSetShaderResources(0, kResources, v.srv); context->VSSetSamplers(0, kSamplers, v.samplers);
        context1->GSSetConstantBuffers1(0, kConstantBuffers, g.cb, g.first, g.count); context->GSSetShaderResources(0, kResources, g.srv); context->GSSetSamplers(0, kSamplers, g.samplers);
        context1->PSSetConstantBuffers1(0, kConstantBuffers, p.cb, p.first, p.count); context->PSSetShaderResources(0, kResources, p.srv); context->PSSetSamplers(0, kSamplers, p.samplers);
        context->VSSetShader(shader<ID3D11VertexShader>(s, Stage::Vertex), nullptr, 0);
        context->GSSetShader(shader<ID3D11GeometryShader>(s, Stage::Geometry), nullptr, 0);
        context->PSSetShader(shader<ID3D11PixelShader>(s, Stage::Pixel), nullptr, 0);
        context->IASetInputLayout(layout(s));
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY(s.topology));
        for (uint32_t i = 0; i < kVertexBuffers; ++i) if (ID3D11Buffer* b = buf(s.vertex_buffers[i].buffer)) context->IASetVertexBuffers(i, 1, &b, &s.vertex_buffers[i].stride, &s.vertex_buffers[i].offset);
        context->IASetIndexBuffer(buf(s.index_buffer), s.index_size == IndexSize::Bits32 ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT, s.index_offset);
        ID3D11RenderTargetView* targets[kTargets];
        UINT n = 0;
        for (UINT i = 0; i < kTargets; ++i) if ((targets[i] = view<ID3D11RenderTargetView>(s.targets[i]))) n = i + 1;
        ID3D11UnorderedAccessView* storage[kStorageViews] = {};
        UINT counters[kStorageViews];
        for (UINT i = n; i < kStorageViews; ++i) { storage[i] = view<ID3D11UnorderedAccessView>(s.pixel_storage[i]); counters[i] = counter(s.pixel_storage[i]); }
        context->OMSetRenderTargetsAndUnorderedAccessViews(n, targets, view<ID3D11DepthStencilView>(s.depth_target), n, kStorageViews - n, storage + n, counters + n);
        context->OMSetBlendState(state<ID3D11BlendState>(ObjectKind::Blend, s.blend.id), s.blend_factor.data(), s.sample_mask);
        context->OMSetDepthStencilState(state<ID3D11DepthStencilState>(ObjectKind::Depth, s.depth.id), s.stencil_ref);
        context->RSSetState(state<ID3D11RasterizerState>(ObjectKind::Raster, s.raster.id));
        context->RSSetViewports(s.viewport_count, reinterpret_cast<const D3D11_VIEWPORT*>(s.viewports.data()));
        context->RSSetScissorRects(s.scissor_count, reinterpret_cast<const D3D11_RECT*>(s.scissors.data()));
    }
    void apply_compute(const PipelineState& s) {
        const Tables c = tables(s.stage(Stage::Compute));
        context1->CSSetConstantBuffers1(0, kConstantBuffers, c.cb, c.first, c.count); context->CSSetShaderResources(0, kResources, c.srv); context->CSSetSamplers(0, kSamplers, c.samplers);
        context->CSSetShader(shader<ID3D11ComputeShader>(s, Stage::Compute), nullptr, 0);
        ID3D11UnorderedAccessView* storage[kStorageViews];
        UINT counters[kStorageViews];
        for (UINT i = 0; i < kStorageViews; ++i) { storage[i] = view<ID3D11UnorderedAccessView>(s.compute_storage[i]); counters[i] = counter(s.compute_storage[i]); }
        context->CSSetUnorderedAccessViews(0, kStorageViews, storage, counters);
    }
    UINT counter(ViewId v) { const auto i = counters_.find(v.id); if (i == counters_.end()) return UINT(-1); const UINT n = i->second; counters_.erase(i); return n; }

    std::map<uint32_t, ComPtr<ID3D11Resource>> resources_;
    std::map<uint32_t, ComPtr<ID3D11View>> views_;
    std::map<uint64_t, ComPtr<ID3D11DeviceChild>> states_;
    std::map<uint32_t, std::vector<Attribute>> layouts_;
    std::map<uint32_t, Shader> shaders_;
    std::map<std::pair<uint32_t, uint32_t>, ComPtr<ID3D11InputLayout>> made_;
    std::map<uint32_t, uint32_t> counters_;
    uint64_t fence_ = 0;
};
}  // namespace

std::unique_ptr<Gpu> create_d3d11_gpu(bool software, std::string* why) {
    auto g = std::make_unique<D3D11Gpu>();
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    const HRESULT r = D3D11CreateDevice(nullptr, software ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, &level, 1, D3D11_SDK_VERSION, &g->device, nullptr, &g->context);
    if (FAILED(r) || FAILED(g->context.As(&g->context1))) { if (why) *why = "no Direct3D 11.1 device"; return nullptr; }
    return g;
}
bool d3d11_lost(Gpu& gpu) { return FAILED(static_cast<D3D11Gpu&>(gpu).device->GetDeviceRemovedReason()); }
}  // namespace d3d11x_test
