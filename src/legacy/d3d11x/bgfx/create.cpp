#include "bgfx/gpu.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x {

std::unique_ptr<BgfxGpu> create_bgfx_gpu(BgfxGpuDesc desc, std::string* why) {
    const d3d::Caps& c = d3d::getCaps();
    if (!c.supported) { if (why) *why = c.reason; return nullptr; }
    return std::make_unique<BgfxGpuImpl>(std::move(desc));
}

BgfxGpuImpl::BgfxGpuImpl(BgfxGpuDesc desc) : desc_(std::move(desc)), caps_(d3d::getCaps()) {
    list_ = d3d::createCommandList("legacy_d3d11x");
    d3d::begin(list_);
}
BgfxGpuImpl::~BgfxGpuImpl() {
    d3d::end(list_);
    d3d::waitIdle();
    d3d::destroy(list_);
    const auto drop = [](auto* p) { if (p) d3d::destroy(p); };
    views_.each(drop); samplers_.each(drop); blends_.each(drop); depths_.each(drop); rasters_.each(drop); layouts_.each(drop);
    shaders_.each([&](NativeShader& s) { drop(s.shader); });
    queries_.each([&](NativeQuery& q) { drop(q.query); });
    resources_.each([&](NativeResource& r) { drop(r.buffer); drop(r.texture); });
}

GpuCaps BgfxGpuImpl::caps() const {
    GpuCaps c;
    c.max_uniform_range = std::min(65536u, caps_.maxConstantBufferSize);
    c.draw_parameters = caps_.features & d3d::Feature::DrawParameters;
    c.geometry_shader = caps_.features & d3d::Feature::GeometryShader;
    c.max_stage_resources = caps_.maxTexturesPerStage;
    return c;
}

bool BgfxGpuImpl::create_resource(ResourceId id, const ResourceDesc& d, std::span<const SubresourceData> data) {
    constexpr uint32_t kCpuWrite = 0x10000, kCpuRead = 0x20000;   // D3D11_CPU_ACCESS_FLAG
    NativeResource r;
    r.desc = d;
    r.staging = d.usage == Usage::Staging;
    const uint32_t count = subresource_count(d);
    if (d.kind == ResourceKind::Buffer || r.staging) {
        const SubresourceLayout last = subresource_layout(d, count - 1);
        d3d::BufferDesc b;
        b.size = uint32_t(last.offset + last.size);
        b.use = d.kind == ResourceKind::Buffer ? buffer_use(d) : 0;
        const bool gpu_writes = d.bind & BindUnorderedAccess;
        if (r.staging || (d.cpu_access & kCpuRead)) b.memory = d3d::Memory::Readback;
        else if (d.usage == Usage::Dynamic || ((d.cpu_access & kCpuWrite) && !gpu_writes)) b.memory = d3d::Memory::Upload;
        std::vector<std::byte> packed;
        if (!data.empty()) {   // one block, laid out as this layer lays out subresources
            packed.assign(b.size, std::byte{0});
            for (uint32_t i = 0; i < count; ++i) {
                const SubresourceLayout l = subresource_layout(d, i);
                if (d.kind == ResourceKind::Buffer) { std::memcpy(packed.data(), data[0].bytes.data(), std::min<size_t>(b.size, data[0].bytes.size())); break; }
                for (uint32_t z = 0; z < l.depth; ++z) for (uint32_t y = 0; y < l.rows; ++y) {
                    const size_t from = size_t(z) * data[i].slice_pitch + size_t(y) * data[i].row_pitch;
                    if (from + l.row_pitch <= data[i].bytes.size()) std::memcpy(packed.data() + l.offset + size_t(z) * l.slice_pitch + size_t(y) * l.row_pitch, data[i].bytes.data() + from, l.row_pitch);
                }
            }
            b.data = packed.data();
        }
        r.buffer = d3d::createBuffer(b);
        if (!r.buffer) { log("buffer of " + std::to_string(b.size) + " bytes"); return false; }
        r.pointer = static_cast<std::byte*>(d3d::getPointer(r.buffer));
        return resources_.put(id.id, r) != nullptr;
    }
    d3d::TextureDesc t = convert(d);
    const bool made_anyway = t.format == d3d::Format::D24S8;   // becomes D32S8 on a GPU without it, and isFormatSupported says so
    if (t.format == d3d::Format::Unknown || (!made_anyway && !d3d::isFormatSupported(t.format, t.flags & d3d::TextureFlag::DepthTarget ? d3d::FormatUse::DepthTarget : d3d::FormatUse::Sampled))) {
        log("no texture format for DXGI format " + std::to_string(uint32_t(d.format)));   // on a phone: BC formats have to be converted first
        return false;
    }
    std::vector<d3d::SubresourceData> parts;
    for (uint32_t i = 0; i < count && !data.empty(); ++i) parts.push_back({data[i].bytes.data(), data[i].row_pitch, data[i].slice_pitch});
    if (!parts.empty()) t.data = parts.data();
    r.texture = d3d::createTexture(t);
    if (!r.texture) { log("texture " + std::to_string(d.width) + "x" + std::to_string(d.height) + " of DXGI format " + std::to_string(uint32_t(d.format))); return false; }
    return resources_.put(id.id, r) != nullptr;
}

bool BgfxGpuImpl::create_view(ViewId id, ResourceId rid, const ViewDesc& v) {
    const NativeResource* r = resources_.get(rid.id);
    if (!r || r->staging) return false;
    const d3d::ViewDesc d = convert(v, r->desc);
    d3d::View* view = r->texture ? d3d::createView(r->texture, d) : d3d::createView(r->buffer, d);
    if (!view) { log("view of DXGI format " + std::to_string(uint32_t(v.format)) + ", offset " + std::to_string(d.offset)); return false; }
    return views_.put(id.id, view) != nullptr;
}
bool BgfxGpuImpl::create_sampler(SamplerId id, const SamplerDesc& d) { d3d::Sampler* s = d3d::createSampler(convert(d)); return s && samplers_.put(id.id, s); }
bool BgfxGpuImpl::create_blend(BlendId id, const BlendDesc& d) { d3d::BlendState* s = d3d::createBlendState(convert(d)); return s && blends_.put(id.id, s); }
bool BgfxGpuImpl::create_depth(DepthId id, const DepthDesc& d) { d3d::DepthState* s = d3d::createDepthState(convert(d)); return s && depths_.put(id.id, s); }
bool BgfxGpuImpl::create_raster(RasterId id, const RasterDesc& d) { d3d::RasterState* s = d3d::createRasterState(convert(d)); return s && rasters_.put(id.id, s); }

bool BgfxGpuImpl::create_layout(LayoutId id, std::span<const Attribute> attributes) {
    std::vector<d3d::VertexElement> e;
    for (const Attribute& a : attributes) {
        const NativeFormat f = native_format(a.format);
        if (!d3d::isFormatSupported(f.format, d3d::FormatUse::Vertex)) { log("no vertex format for DXGI format " + std::to_string(uint32_t(a.format))); return false; }
        e.push_back({a.location, f.format, a.slot, a.offset, a.per_instance, a.step});
    }
    d3d::InputLayout* l = d3d::createInputLayout(e.data(), uint32_t(e.size()));
    return l && layouts_.put(id.id, l);
}

bool BgfxGpuImpl::create_shader(ShaderId id, const TranslatedShader& s, std::span<const std::byte>) {
    std::vector<d3d::Binding> bindings;
    NativeShader n;
    for (const ShaderBinding& b : s.bindings) {
        if (b.kind == BindingKind::ConstantBufferStorage) {   // the library has no binding for constants in a storage buffer yet
            log("shader: constant buffer b" + std::to_string(b.slot) + " of " + std::to_string(b.size) + " bytes is larger than this device can show at once");
            return false;
        }
        bindings.push_back(convert(b, 0));
        const uint8_t slot = uint8_t(b.slot);
        switch (b.kind) {
            case BindingKind::ConstantBuffer: n.constants.push_back(slot); break;
            case BindingKind::Texture: case BindingKind::TexelBuffer: case BindingKind::StorageRead: n.resources.push_back(slot); break;
            case BindingKind::Sampler: n.samplers.push_back(slot); break;
            default: n.storage.push_back(slot); break;
        }
    }
    for (auto* v : {&n.constants, &n.resources, &n.samplers, &n.storage}) std::sort(v->begin(), v->end());
    d3d::ShaderDesc d;
    d.stage = convert(s.kind); d.code = s.spirv.data(); d.codeSize = uint32_t(s.spirv.size() * 4); d.bindings = bindings.data(); d.numBindings = uint32_t(bindings.size());
    const char* error = nullptr;
    n.shader = d3d::createShader(d, &error);
    if (!n.shader) { log(std::string("shader: ") + (error ? error : "refused")); return false; }
    return shaders_.put(id.id, std::move(n)) != nullptr;
}

bool BgfxGpuImpl::create_query(QueryId id, QueryType type) {
    NativeQuery q;
    q.type = type;
    if (type == QueryType::Occlusion || type == QueryType::OcclusionPredicate) q.query = d3d::createQuery(d3d::QueryType::Occlusion);
    else if (type == QueryType::Timestamp) q.query = d3d::createQuery(d3d::QueryType::Timestamp);
    return queries_.put(id.id, q) != nullptr;
}

// The library keeps an object until the GPU is done with it; here only the state that names it has to go.
void BgfxGpuImpl::destroy(ObjectKind::Value kind, uint32_t id) {
    const auto drop = [&](auto& table) { if (auto* p = table.get(id); p && *p) { d3d::destroy(*p); *p = nullptr; } };
    switch (kind) {
        case ObjectKind::Resource:
            if (NativeResource* r = resources_.get(id)) { if (r->buffer) d3d::destroy(r->buffer); if (r->texture) d3d::destroy(r->texture); *r = {}; }
            break;
        case ObjectKind::View: drop(views_); counters_.erase(id); break;
        case ObjectKind::Sampler: drop(samplers_); break;
        case ObjectKind::Blend: drop(blends_); break;
        case ObjectKind::Depth: drop(depths_); break;
        case ObjectKind::Raster: drop(rasters_); break;
        case ObjectKind::Layout: drop(layouts_); break;
        case ObjectKind::Shader: if (NativeShader* s = shaders_.get(id)) { if (s->shader) d3d::destroy(s->shader); *s = {}; } break;
        case ObjectKind::Query: if (NativeQuery* q = queries_.get(id)) { if (q->query) d3d::destroy(q->query); *q = {}; } break;
        default: break;
    }
    state_known_ = false;
}

}  // namespace nue::d3d11x
