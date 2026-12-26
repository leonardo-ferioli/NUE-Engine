#include "placed/placed.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x {

PlacedGpu::PlacedGpu(Gpu& inner, std::function<void(const std::string&)> log) : impl_(std::make_unique<Impl>(inner, std::move(log))) {}
PlacedGpu::~PlacedGpu() = default;
void PlacedGpu::set_hold_memory(HoldMemory hold) { impl_->hold = std::move(hold); }
void PlacedGpu::memory_changed() { impl_->change(Impl::What::All); }
void PlacedGpu::memory_changed(const void* where, uint64_t bytes) {
    const uintptr_t from = uintptr_t(where);
    if (bytes > UINTPTR_MAX - from) impl_->change(Impl::What::All); else impl_->change(Impl::What::Range, from, from + uintptr_t(bytes));
}
void PlacedGpu::buffers_changed() { impl_->change(Impl::What::Buffers); }
PlacedStats PlacedGpu::stats() const { return impl_->stats; }

// ---- creation
// The same texels, whichever member of a format's family the texture was made with; and the member that depth can be drawn to and read with.
static Format depth_family(Format f) {
    const uint32_t v = uint32_t(f);
    return v >= 19 && v <= 22 ? Format::R32G8X24_TYPELESS : v >= 39 && v <= 43 ? Format::R32_TYPELESS : v >= 44 && v <= 47 ? Format::R24G8_TYPELESS : v >= 53 && v <= 59 ? Format::R16_TYPELESS : f;
}
static bool same_depth(const ResourceDesc& a, const ResourceDesc& b) {
    return a.kind == b.kind && a.width == b.width && a.height == b.height && a.layers == b.layers && a.mips == b.mips && a.samples == b.samples
        && depth_family(a.format) == depth_family(b.format) && (a.misc & MiscTextureCube) == (b.misc & MiscTextureCube);
}
bool PlacedGpu::Impl::share_depth(Placed& p, const ResourceDesc& d) {
    std::lock_guard lock(depth_mutex);
    const auto [first, last] = depth.equal_range(uintptr_t(p.memory));
    for (auto it = first; it != last; ++it) if (same_depth(it->second->desc, d)) { ++it->second->users; p.depth = it->second; return true; }
    auto t = std::make_shared<DepthTwin>();
    t->desc = d; t->memory = p.memory; t->layout = p.layout; t->users = 1;
    t->desc.bind |= BindShaderResource; t->desc.format = depth_family(d.format);     // the texture that is read may come after the one that is drawn to
    if (free_twins.empty()) t->id = ResourceId{next_twin++}; else { t->id = ResourceId{free_twins.back()}; free_twins.pop_back(); }
    if (!gpu.create_resource(t->id, t->desc, {})) { free_twins.push_back(t->id.id); return false; }
    depth.emplace(uintptr_t(p.memory), t);
    p.depth = std::move(t);
    return true;
}
void PlacedGpu::Impl::leave_depth(Placed& p) {
    std::lock_guard lock(depth_mutex);
    if (--p.depth->users) return;
    gpu.destroy(ObjectKind::Resource, p.depth->id.id);
    free_twins.push_back(p.depth->id.id);
    std::erase_if(depth, [&](const auto& d) { return d.second == p.depth; });
}
bool PlacedGpu::create_placed(ResourceId id, const ResourceDesc& desc, const Placement& where) {
    auto p = std::make_shared<Placed>();
    p->id = id; p->desc = desc; p->memory = where.memory.data();
    p->bytes = where.memory.size();
    ResourceDesc d = desc;   // the twin
    d.usage = Usage::Default; d.cpu_access = 0;
    if (d.kind == ResourceKind::Buffer) {
        if (where.memory.size() < d.width) return false;
        if (!(d.bind & BindUnorderedAccess)) { d.usage = Usage::Dynamic; d.cpu_access = 0x10000; }
        p->sums.assign(1, 0); p->small = d.width <= kSmall;
    } else {
        if (!tiling::compute(d, where.tile_mode, p->layout, where.pitch)) {
            if (impl_->log) impl_->log("no layout for tile mode " + std::to_string(where.tile_mode) + ", format " + std::to_string(uint32_t(d.format)));
            return false;
        }
        p->gpu_owned = (d.bind & (BindRenderTarget | BindDepthStencil)) || d.samples > 1;
        if (!p->gpu_owned && where.memory.size() < p->layout.size) { if (impl_->log) impl_->log("the memory of a placed texture is too small"); return false; }
        p->sums.assign(subresource_count(d), 0); p->blank.assign(p->sums.size(), 0); p->looked.assign(p->sums.size(), 0);
    }
    if (d.bind & BindDepthStencil ? !impl_->share_depth(*p, d) : !impl_->gpu.create_resource(id, d, {})) return false;
    if (d.bind & (BindVertexBuffer | BindIndexBuffer | 0x10)) ++impl_->input_buffers;
    ++impl_->alive;
    return impl_->placed.put(id.id, std::move(p)) != nullptr;
}
bool PlacedGpu::create_view(ViewId id, ResourceId r, const ViewDesc& d) {
    Placed* p = impl_->find(r);
    if (p && !p->gpu_owned && p->desc.mips > 1 && d.kind == ViewKind::ShaderResource) {
        std::lock_guard lock(impl_->views_mutex);
        if (!impl_->make_view(*p, id, d)) return false;
        p->views.emplace_back(id, d);
    } else if (!impl_->gpu.create_view(id, impl_->twin(r), d)) return false;
    impl_->view_resource.put(id.id, p ? Impl::ViewOf{r.id, p} : Impl::ViewOf{});
    if (p && p->depth && d.kind == ViewKind::DepthStencil && !(d.flags & (ViewReadOnlyDepth | ViewReadOnlyStencil))) { std::lock_guard lock(impl_->depth_mutex); p->depth->views.push_back(id.id); }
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
    auto* slot = kind == ObjectKind::Resource ? impl_->placed.get(id) : nullptr;
    if (!slot || !*slot || !(*slot)->depth) impl_->gpu.destroy(kind, id);
    if (kind == ObjectKind::View) {
        if (Impl::ViewOf* r = impl_->view_resource.get(id); r && r->resource) {
            if (Placed* p = impl_->find(ResourceId{r->resource}); p) {
                if (p->depth) { std::lock_guard lock(impl_->depth_mutex); std::erase(p->depth->views, id); }
                std::lock_guard lock(impl_->views_mutex);
                std::erase_if(p->views, [&](const auto& v) { return v.first.id == id; });
            }
            *r = {};
        }
        return;
    }
    if (!slot || !*slot) return;
    const std::shared_ptr<Placed> p = std::exchange(*slot, nullptr);
    if (p->desc.bind & (BindVertexBuffer | BindIndexBuffer | 0x10)) --impl_->input_buffers;
    --impl_->alive;
    if (p->depth) impl_->leave_depth(*p);
}

// ---- work
void PlacedGpu::Impl::stage(const PipelineState& state, Stage stage, uint32_t dirty) {
    const StageState& s = state.stage(stage);
    const Reads* r = s.shader ? shaders.get(s.shader.id) : nullptr;
    if (!r) return;
    for (const uint8_t i : r->constants) read_constants(s.constants[i]);
    uint64_t& last = looked[size_t(stage)];
    const uint64_t now = generation.load(std::memory_order_acquire);
    if (last == now && !(dirty & DirtyStage << uint32_t(stage))) return;
    last = now;         // until the next picture: refresh() may leave a texture for that one
    for (const uint8_t i : r->resources) if (Placed* p = find(s.resources[i])) { read(p); if (p->small) last = 0; }
}
void PlacedGpu::Impl::before_draw(const PipelineState& s, uint32_t dirty, bool indexed) {
    if (!alive.load(std::memory_order_relaxed)) return;
    for (uint32_t i = 0; i < uint32_t(Stage::Compute); ++i) stage(s, Stage(i), dirty);
    if (input_buffers.load(std::memory_order_relaxed)) {
        for (const VertexBuffer& b : s.vertex_buffers) read(find(b.buffer));
        if (indexed) read(find(s.index_buffer));
    }
    for (const ViewId v : s.pixel_storage) if (v) written(find(v));
}
void PlacedGpu::Impl::before_dispatch(const PipelineState& s, uint32_t dirty) {
    if (!alive.load(std::memory_order_relaxed)) return;
    stage(s, Stage::Compute, dirty);
    for (const ViewId v : s.compute_storage) if (v) if (Placed* p = find(v)) { read(p, true); written(p); }
}
void PlacedGpu::draw(const PipelineState& s, uint32_t dirty, const DrawArgs& a) { impl_->before_draw(s, dirty, a.indexed); impl_->gpu.draw(s, dirty, a); }
void PlacedGpu::draw_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset, bool indexed) {
    impl_->before_draw(s, dirty, indexed);
    impl_->read(impl_->find(args));
    impl_->gpu.draw_indirect(s, dirty, args, offset, indexed);
}
void PlacedGpu::dispatch(const PipelineState& s, uint32_t dirty, uint32_t x, uint32_t y, uint32_t z) { impl_->before_dispatch(s, dirty); impl_->gpu.dispatch(s, dirty, x, y, z); }
void PlacedGpu::dispatch_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset) {
    impl_->before_dispatch(s, dirty);
    impl_->read(impl_->find(args));
    impl_->gpu.dispatch_indirect(s, dirty, args, offset);
}
void PlacedGpu::clear_storage(ViewId v, const std::array<uint32_t, 4>& bits, bool f) { impl_->written(impl_->find(v)); impl_->gpu.clear_storage(v, bits, f); }

bool PlacedGpu::fill_depth(const void* memory, uint64_t bytes, uint32_t value) {
    const uintptr_t from = uintptr_t(memory);
    std::lock_guard lock(impl_->depth_mutex);
    auto it = impl_->depth.upper_bound(from);
    if (it == impl_->depth.begin()) return false;
    const uintptr_t base = std::prev(it)->first;
    const uint64_t at = from - base;
    bool found = false;
    for (it = impl_->depth.lower_bound(base); it != impl_->depth.end() && it->first == base; ++it) {        // whatever the title uses that memory for next
        const DepthTwin& p = *it->second;
        if (at >= p.layout.size) continue;
        found = true;
        for (uint32_t i = 0; i < p.layout.plane_count && !p.views.empty(); ++i) {
            const tiling::Plane& plane = p.layout.planes[i];
            if (plane.kind == tiling::PlaneKind::HTile || at > plane.offset || at + bytes < plane.offset + plane.size) continue;   // clearing part of a plane is not known
            float depth;
            std::memcpy(&depth, &value, 4);
            impl_->gpu.clear_depth(ViewId{p.views.back()}, plane.kind == tiling::PlaneKind::Depth ? ClearDepth : ClearStencil, std::clamp(depth, 0.0f, 1.0f), uint8_t(value));
        }
    }
    return found;
}

// ---- transfers
Mapped PlacedGpu::map(ResourceId r, uint32_t sub, MapType t, bool no_wait) { return impl_->gpu.map(impl_->twin(r), sub, t, no_wait); }
void PlacedGpu::unmap(ResourceId r, uint32_t sub) { impl_->gpu.unmap(impl_->twin(r), sub); }
void PlacedGpu::update(ResourceId r, uint32_t sub, const Box* b, const SubresourceData& d) { Placed* p = impl_->find(r); impl_->read(p, true); impl_->written(p); impl_->gpu.update(impl_->twin(r), sub, b, d); }
void PlacedGpu::copy_resource(ResourceId d, ResourceId s) {
    if (impl_->twin(d) == impl_->twin(s)) return;                       // two depth textures in the same memory
    impl_->read(impl_->find(s), true); impl_->written(impl_->find(d));
    impl_->gpu.copy_resource(impl_->twin(d), impl_->twin(s));
}
void PlacedGpu::copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* b) {
    if (d != s && impl_->twin(d) == impl_->twin(s) && ds == ss && x == (b ? b->left : 0) && y == (b ? b->top : 0) && z == (b ? b->front : 0)) return;     // the same, onto itself
    Placed* to = impl_->find(d);
    impl_->read(impl_->find(s), true); impl_->read(to, true); impl_->written(to);
    impl_->gpu.copy_region(impl_->twin(d), ds, x, y, z, impl_->twin(s), ss, b);
}
void PlacedGpu::copy_counter(ResourceId d, uint32_t offset, ViewId v) { impl_->written(impl_->find(d)); impl_->gpu.copy_counter(d, offset, v); }
void PlacedGpu::resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) { impl_->written(impl_->find(d)); impl_->gpu.resolve(impl_->twin(d), ds, impl_->twin(s), ss, f); }
void PlacedGpu::generate_mips(ViewId v) { Placed* p = impl_->find(v); impl_->read(p, true); impl_->written(p); impl_->gpu.generate_mips(v); }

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
void PlacedGpu::present(ResourceId image, uint32_t interval) { ++impl_->picture; impl_->looked.fill(0); impl_->gpu.present(image, interval); }

}  // namespace nue::d3d11x
