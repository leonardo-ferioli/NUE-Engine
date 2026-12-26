#include "placed/placed.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x {

PlacedGpu::PlacedGpu(Gpu& inner, std::function<void(const std::string&)> log) : impl_(std::make_unique<Impl>(inner, std::move(log))) {}
PlacedGpu::~PlacedGpu() = default;
void PlacedGpu::memory_changed() { impl_->generation.fetch_add(1, std::memory_order_release); }
PlacedStats PlacedGpu::stats() const { return impl_->stats; }

// ---- creation
bool PlacedGpu::create_placed(ResourceId id, const ResourceDesc& desc, const Placement& where) {
    auto p = std::make_shared<Placed>();
    p->id = id; p->desc = desc; p->memory = where.memory.data();
    ResourceDesc d = desc;   // the twin
    d.usage = Usage::Default; d.cpu_access = 0;
    if (d.kind == ResourceKind::Buffer) {
        if (where.memory.size() < d.width) return false;
        if (!(d.bind & BindUnorderedAccess)) { d.usage = Usage::Dynamic; d.cpu_access = 0x10000; }
        p->sums.assign(1, 0);
    } else {
        if (!tiling::compute(d, where.tile_mode, p->layout, where.pitch)) {
            if (impl_->log) impl_->log("no layout for tile mode " + std::to_string(where.tile_mode) + ", format " + std::to_string(uint32_t(d.format)));
            return false;
        }
        p->gpu_owned = (d.bind & (BindRenderTarget | BindDepthStencil)) || d.samples > 1;
        if (!p->gpu_owned && where.memory.size() < p->layout.size) { if (impl_->log) impl_->log("the memory of a placed texture is too small"); return false; }
        p->sums.assign(subresource_count(d), 0);
    }
    if (!impl_->gpu.create_resource(id, d, {})) return false;
    if (d.bind & (BindVertexBuffer | BindIndexBuffer | 0x10)) ++impl_->input_buffers;
    if (d.bind & BindDepthStencil) { std::lock_guard lock(impl_->depth_mutex); impl_->depth[uintptr_t(p->memory)] = p; }
    ++impl_->alive;
    return impl_->placed.put(id.id, std::move(p)) != nullptr;
}
bool PlacedGpu::create_view(ViewId id, ResourceId r, const ViewDesc& d) {
    if (!impl_->gpu.create_view(id, r, d)) return false;
    Placed* p = impl_->find(r);
    impl_->view_resource.put(id.id, p ? r.id : 0u);
    if (p && d.kind == ViewKind::DepthStencil && !(d.flags & (ViewReadOnlyDepth | ViewReadOnlyStencil))) p->depth_view = id.id;
    return true;
}
bool PlacedGpu::create_shader(ShaderId id, const TranslatedShader& s, std::span<const std::byte> dxbc) {
    if (!impl_->gpu.create_shader(id, s, dxbc)) return false;
    Reads r;
    for (const ShaderBinding& b : s.bindings) switch (b.kind) {
        case BindingKind::ConstantBuffer: case BindingKind::ConstantBufferStorage: r.constants.push_back(uint8_t(b.slot)); break;
        case BindingKind::Texture: case BindingKind::TexelBuffer: case BindingKind::StorageRead: r.resources.push_back(uint8_t(b.slot)); break;
        default: break;
    }
    return impl_->shaders.put(id.id, std::move(r)) != nullptr;
}
void PlacedGpu::destroy(ObjectKind::Value kind, uint32_t id) {
    impl_->gpu.destroy(kind, id);
    if (kind == ObjectKind::View) {
        if (uint32_t* r = impl_->view_resource.get(id); r && *r) {
            if (Placed* p = impl_->find(ResourceId{*r}); p && p->depth_view == id) p->depth_view = 0;
            *r = 0;
        }
        return;
    }
    auto* slot = kind == ObjectKind::Resource ? impl_->placed.get(id) : nullptr;
    if (!slot || !*slot) return;
    const std::shared_ptr<Placed> p = std::exchange(*slot, nullptr);
    if (p->desc.bind & (BindVertexBuffer | BindIndexBuffer | 0x10)) --impl_->input_buffers;
    --impl_->alive;
    std::lock_guard lock(impl_->depth_mutex);
    if (const auto it = impl_->depth.find(uintptr_t(p->memory)); it != impl_->depth.end() && it->second == p) impl_->depth.erase(it);
}

// ---- work
void PlacedGpu::Impl::stage(const StageState& s) {
    const Reads* r = s.shader ? shaders.get(s.shader.id) : nullptr;
    if (!r) return;
    for (const uint8_t i : r->constants) read(find(s.constants[i].buffer));
    for (const uint8_t i : r->resources) read(find(s.resources[i]));
}
void PlacedGpu::Impl::before_draw(const PipelineState& s, bool indexed) {
    if (!alive.load(std::memory_order_relaxed)) return;
    for (uint32_t i = 0; i < uint32_t(Stage::Compute); ++i) stage(s.stages[i]);
    if (input_buffers.load(std::memory_order_relaxed)) {
        for (const VertexBuffer& b : s.vertex_buffers) read(find(b.buffer));
        if (indexed) read(find(s.index_buffer));
    }
    for (const ViewId v : s.pixel_storage) if (v) written(find(v));
}
void PlacedGpu::Impl::before_dispatch(const PipelineState& s) {
    if (!alive.load(std::memory_order_relaxed)) return;
    stage(s.stage(Stage::Compute));
    for (const ViewId v : s.compute_storage) if (v) if (Placed* p = find(v)) { read(p); written(p); }
}
void PlacedGpu::draw(const PipelineState& s, uint32_t dirty, const DrawArgs& a) { impl_->before_draw(s, a.indexed); impl_->gpu.draw(s, dirty, a); }
void PlacedGpu::draw_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset, bool indexed) {
    impl_->before_draw(s, indexed);
    impl_->read(impl_->find(args));
    impl_->gpu.draw_indirect(s, dirty, args, offset, indexed);
}
void PlacedGpu::dispatch(const PipelineState& s, uint32_t dirty, uint32_t x, uint32_t y, uint32_t z) { impl_->before_dispatch(s); impl_->gpu.dispatch(s, dirty, x, y, z); }
void PlacedGpu::dispatch_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset) {
    impl_->before_dispatch(s);
    impl_->read(impl_->find(args));
    impl_->gpu.dispatch_indirect(s, dirty, args, offset);
}
void PlacedGpu::clear_storage(ViewId v, const std::array<uint32_t, 4>& bits, bool f) { impl_->written(impl_->find(v)); impl_->gpu.clear_storage(v, bits, f); }

bool PlacedGpu::fill_depth(const void* memory, uint64_t bytes, uint32_t value) {
    const uintptr_t from = uintptr_t(memory);
    std::shared_ptr<Placed> p;
    {
        std::lock_guard lock(impl_->depth_mutex);
        auto it = impl_->depth.upper_bound(from);
        if (it == impl_->depth.begin()) return false;
        p = (--it)->second;
    }
    const uint64_t at = from - uintptr_t(p->memory);
    if (at >= p->layout.size) return false;
    for (uint32_t i = 0; i < p->layout.plane_count; ++i) {
        const tiling::Plane& plane = p->layout.planes[i];
        if (plane.kind == tiling::PlaneKind::HTile || at > plane.offset || at + bytes < plane.offset + plane.size) continue;   // clearing part of a plane is not known
        float depth;
        std::memcpy(&depth, &value, 4);
        const uint32_t view = p->depth_view.load();
        if (view) impl_->gpu.clear_depth(ViewId{view}, plane.kind == tiling::PlaneKind::Depth ? ClearDepth : ClearStencil, std::clamp(depth, 0.0f, 1.0f), uint8_t(value));
    }
    return true;
}

// ---- transfers
Mapped PlacedGpu::map(ResourceId r, uint32_t sub, MapType t, bool no_wait) { return impl_->gpu.map(r, sub, t, no_wait); }
void PlacedGpu::unmap(ResourceId r, uint32_t sub) { impl_->gpu.unmap(r, sub); }
void PlacedGpu::update(ResourceId r, uint32_t sub, const Box* b, const SubresourceData& d) { Placed* p = impl_->find(r); impl_->read(p); impl_->written(p); impl_->gpu.update(r, sub, b, d); }
void PlacedGpu::copy_resource(ResourceId d, ResourceId s) { impl_->read(impl_->find(s)); impl_->written(impl_->find(d)); impl_->gpu.copy_resource(d, s); }
void PlacedGpu::copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* b) {
    Placed* to = impl_->find(d);
    impl_->read(impl_->find(s)); impl_->read(to); impl_->written(to);
    impl_->gpu.copy_region(d, ds, x, y, z, s, ss, b);
}
void PlacedGpu::copy_counter(ResourceId d, uint32_t offset, ViewId v) { impl_->written(impl_->find(d)); impl_->gpu.copy_counter(d, offset, v); }
void PlacedGpu::resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) { impl_->written(impl_->find(d)); impl_->gpu.resolve(d, ds, s, ss, f); }
void PlacedGpu::generate_mips(ViewId v) { Placed* p = impl_->find(v); impl_->read(p); impl_->written(p); impl_->gpu.generate_mips(v); }

// ---- the rest passes through
GpuCaps PlacedGpu::caps() const { return impl_->gpu.caps(); }
bool PlacedGpu::create_resource(ResourceId id, const ResourceDesc& d, std::span<const SubresourceData> data) { return impl_->gpu.create_resource(id, d, data); }
bool PlacedGpu::create_sampler(SamplerId id, const SamplerDesc& d) { return impl_->gpu.create_sampler(id, d); }
bool PlacedGpu::create_blend(BlendId id, const BlendDesc& d) { return impl_->gpu.create_blend(id, d); }
bool PlacedGpu::create_depth(DepthId id, const DepthDesc& d) { return impl_->gpu.create_depth(id, d); }
bool PlacedGpu::create_raster(RasterId id, const RasterDesc& d) { return impl_->gpu.create_raster(id, d); }
bool PlacedGpu::create_layout(LayoutId id, std::span<const Attribute> a) { return impl_->gpu.create_layout(id, a); }
bool PlacedGpu::create_query(QueryId id, QueryType t) { return impl_->gpu.create_query(id, t); }
void PlacedGpu::clear_color(ViewId v, const std::array<float, 4>& c) { impl_->gpu.clear_color(v, c); }
void PlacedGpu::clear_depth(ViewId v, uint32_t flags, float d, uint8_t s) { impl_->gpu.clear_depth(v, flags, d, s); }
void PlacedGpu::set_counter(ViewId v, uint32_t n) { impl_->gpu.set_counter(v, n); }
void PlacedGpu::begin_query(QueryId q) { impl_->gpu.begin_query(q); }
void PlacedGpu::end_query(QueryId q) { impl_->gpu.end_query(q); }
bool PlacedGpu::query_result(QueryId q, std::span<std::byte> out) { return impl_->gpu.query_result(q, out); }
uint64_t PlacedGpu::insert_fence() { return impl_->gpu.insert_fence(); }
bool PlacedGpu::fence_done(uint64_t f) { return impl_->gpu.fence_done(f); }
void PlacedGpu::wait_fence(uint64_t f) { impl_->gpu.wait_fence(f); }
void PlacedGpu::write_when_done(void* where, uint64_t value, uint32_t bytes) { impl_->gpu.write_when_done(where, value, bytes); }
void PlacedGpu::flush() { impl_->gpu.flush(); }
void PlacedGpu::present(ResourceId image, uint32_t interval) { impl_->gpu.present(image, interval); }

}  // namespace nue::d3d11x
