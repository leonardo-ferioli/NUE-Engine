#include "nue_legacy/d3d11x/null_gpu.hpp"
#include "device/store.hpp"
#include <algorithm>
#include <cstring>
#include <map>

namespace nue::d3d11x {

namespace {
// FNV-1a over values, never over structs with padding.
struct Hasher {
    uint64_t h = 0xcbf29ce484222325ull;
    void bytes(std::span<const std::byte> b) { for (const std::byte x : b) h = (h ^ uint8_t(x)) * 0x100000001b3ull; }
    template <class T> void one(const T& v) {
        static_assert(std::is_arithmetic_v<T> || std::is_enum_v<T>);
        if constexpr (std::is_same_v<T, bool>) { one(uint8_t(v)); }
        else bytes(std::as_bytes(std::span<const T>(&v, 1)));
    }
    template <class... T> void add(const T&... v) { (one(v), ...); }
};
struct Object { ResourceDesc desc; std::vector<std::byte> own; std::span<std::byte> memory; };
}  // namespace

struct NullGpu::Impl {
    GpuCaps caps;
    Hasher h;
    uint64_t calls = 0, fence = 0, done = 0;
    bool automatic = true;
    std::map<uint32_t, Object> resources;
    std::map<uint32_t, std::vector<ShaderBinding>> shaders;
    std::map<uint32_t, uint64_t> queries;                              // id -> number of draws between begin and end
    struct Write { void* where; uint64_t value; uint32_t bytes; };
    std::vector<Write> writes;
    uint64_t draws = 0;

    template <class... T> void call(uint32_t code, const T&... v) { ++calls; h.add(code, v...); }
    Object* get(ResourceId r) { const auto it = resources.find(r.id); return it == resources.end() ? nullptr : &it->second; }
    std::span<std::byte> part(ResourceId r, uint32_t sub, SubresourceLayout& l) {
        Object* o = get(r);
        if (!o || sub >= subresource_count(o->desc)) return {};
        l = subresource_layout(o->desc, sub);
        return l.offset + l.size <= o->memory.size() ? o->memory.subspan(l.offset, l.size) : std::span<std::byte>{};
    }
    void fill(ResourceId r, uint32_t sub, const Box* box, const SubresourceData& d);
    void stage(const PipelineState& s, Stage which);
    void state(const PipelineState& s);
};

void NullGpu::Impl::fill(ResourceId r, uint32_t sub, const Box* box, const SubresourceData& d) {
    SubresourceLayout l;
    const std::span<std::byte> to = part(r, sub, l);
    if (to.empty()) return;
    const Object& o = resources.at(r.id);
    if (o.desc.kind == ResourceKind::Buffer) {
        const size_t at = box ? box->left : 0, n = std::min<size_t>(box ? box->right - box->left : to.size(), d.bytes.size());
        if (at < to.size()) std::memcpy(to.data() + at, d.bytes.data(), std::min(n, to.size() - at));
        return;
    }
    const FormatInfo f = format_info(o.desc.format);
    const Box b = box ? *box : Box{0, 0, 0, l.width, l.height, l.depth};
    const uint32_t x = b.left / f.block * f.bytes, row = (std::min(b.right, l.width) - b.left + f.block - 1) / f.block * f.bytes;
    for (uint32_t z = b.front; z < std::min(b.back, l.depth); ++z) {
        for (uint32_t y = b.top / f.block; y < (std::min(b.bottom, l.height) + f.block - 1) / f.block; ++y) {
            const size_t from = size_t(z - b.front) * d.slice_pitch + size_t(y - b.top / f.block) * d.row_pitch;
            if (from + row > d.bytes.size()) return;
            std::memcpy(to.data() + size_t(z) * l.slice_pitch + size_t(y) * l.row_pitch + x, d.bytes.data() + from, row);
        }
    }
}

// Only what the bound shader reads counts, so a stale binding does not change the hash.
void NullGpu::Impl::stage(const PipelineState& s, Stage which) {
    const StageState& st = s.stage(which);
    h.add(uint32_t(which), st.shader.id);
    const auto it = shaders.find(st.shader.id);
    if (it == shaders.end()) return;
    for (const ShaderBinding& b : it->second) {
        switch (b.kind) {
            case BindingKind::ConstantBuffer: case BindingKind::ConstantBufferStorage: { const ConstantRange& c = st.constants[b.slot]; h.add(b.binding, c.buffer.id, c.first, c.count); break; }
            case BindingKind::Texture: case BindingKind::TexelBuffer: case BindingKind::StorageRead: h.add(b.binding, st.resources[b.slot].id); break;
            case BindingKind::Sampler: h.add(b.binding, st.samplers[b.slot].id); break;
            default: h.add(b.binding, (which == Stage::Compute ? s.compute_storage : s.pixel_storage)[b.slot].id); break;
        }
    }
}

void NullGpu::Impl::state(const PipelineState& s) {
    for (const Stage st : {Stage::Vertex, Stage::Hull, Stage::Domain, Stage::Geometry, Stage::Pixel}) if (s.stage(st).shader) stage(s, st);
    h.add(s.layout.id, uint32_t(s.topology), s.index_buffer.id, uint32_t(s.index_size), s.index_offset);
    for (const VertexBuffer& b : s.vertex_buffers) if (b.buffer) h.add(b.buffer.id, b.stride, b.offset);
    for (const ViewId v : s.targets) h.add(v.id);
    h.add(s.depth_target.id, s.blend.id, s.blend_factor[0], s.blend_factor[1], s.blend_factor[2], s.blend_factor[3], s.sample_mask, s.depth.id, s.stencil_ref, s.raster.id);
    for (uint32_t i = 0; i < s.viewport_count; ++i) { const Viewport& v = s.viewports[i]; h.add(v.x, v.y, v.width, v.height, v.min_depth, v.max_depth); }
    for (uint32_t i = 0; i < s.scissor_count; ++i) { const Rect& r = s.scissors[i]; h.add(r.left, r.top, r.right, r.bottom); }
}

NullGpu::NullGpu(GpuCaps caps) : impl_(std::make_unique<Impl>()) { impl_->caps = caps; }
NullGpu::~NullGpu() = default;
uint64_t NullGpu::hash() const { return impl_->h.h; }
uint64_t NullGpu::calls() const { return impl_->calls; }
std::span<const std::byte> NullGpu::memory(ResourceId r) const { const Object* o = impl_->get(r); return o ? std::span<const std::byte>(o->memory) : std::span<const std::byte>{}; }
void NullGpu::set_fences_done(bool automatic) { impl_->automatic = automatic; }
void NullGpu::finish_fences() {
    impl_->done = impl_->fence;
    for (const Impl::Write& w : impl_->writes) store_release(w.where, w.value, w.bytes);
    impl_->writes.clear();
}
GpuCaps NullGpu::caps() const { return impl_->caps; }

bool NullGpu::create_resource(ResourceId id, const ResourceDesc& d, std::span<const SubresourceData> data) {
    Object& o = impl_->resources[id.id];
    o.desc = d;
    const SubresourceLayout last = subresource_layout(d, subresource_count(d) - 1);
    o.own.assign(last.offset + last.size, std::byte{0});
    o.memory = o.own;
    impl_->call(1, id.id, uint32_t(d.kind), d.width, d.height, d.depth, d.layers, d.mips, d.samples, uint32_t(d.format), uint32_t(d.usage), d.bind, d.cpu_access, d.misc, d.stride);
    for (uint32_t i = 0; i < data.size() && i < subresource_count(d); ++i) impl_->fill(id, i, nullptr, data[i]);
    if (!data.empty()) impl_->h.bytes(o.memory);
    return true;
}
bool NullGpu::create_placed(ResourceId id, const ResourceDesc& d, const Placement& p) {
    impl_->resources[id.id] = {d, {}, p.memory};
    impl_->call(2, id.id, uint32_t(d.kind), d.width, d.height, d.depth, d.layers, d.mips, uint32_t(d.format), uint64_t(p.memory.size()));
    return true;
}
bool NullGpu::create_view(ViewId id, ResourceId r, const ViewDesc& d) {
    impl_->call(3, id.id, r.id, uint32_t(d.kind), uint32_t(d.dim), uint32_t(d.format), d.first_mip, d.mips, d.first_layer, d.layers, d.first_element, d.elements, d.flags);
    return true;
}
bool NullGpu::create_sampler(SamplerId id, const SamplerDesc& d) {
    impl_->call(4, id.id, d.filter, d.address_u, d.address_v, d.address_w, d.mip_bias, d.max_anisotropy, uint32_t(d.comparison), d.border[0], d.border[1], d.border[2], d.border[3], d.min_lod, d.max_lod);
    return true;
}
bool NullGpu::create_blend(BlendId id, const BlendDesc& d) {
    impl_->call(5, id.id, d.alpha_to_coverage);
    for (const TargetBlend& t : d.targets) impl_->h.add(t.enable, t.src, t.dst, t.op, t.src_alpha, t.dst_alpha, t.op_alpha, t.write_mask);
    return true;
}
bool NullGpu::create_depth(DepthId id, const DepthDesc& d) {
    impl_->call(6, id.id, d.depth, d.depth_write, uint32_t(d.comparison), d.stencil, d.read_mask, d.write_mask);
    for (const StencilFace* f : {&d.front, &d.back}) impl_->h.add(f->fail, f->depth_fail, f->pass, uint32_t(f->comparison));
    return true;
}
bool NullGpu::create_raster(RasterId id, const RasterDesc& d) {
    impl_->call(7, id.id, d.wireframe, d.cull, d.front_ccw, d.depth_bias, d.depth_bias_clamp, d.slope_bias, d.depth_clip, d.scissor, d.multisample, d.line_aa);
    return true;
}
bool NullGpu::create_layout(LayoutId id, std::span<const Attribute> a) {
    impl_->call(8, id.id, uint32_t(a.size()));
    for (const Attribute& x : a) impl_->h.add(x.location, uint32_t(x.format), x.slot, x.offset, x.per_instance, x.step);
    return true;
}
bool NullGpu::create_shader(ShaderId id, const TranslatedShader& s, std::span<const std::byte>) {
    impl_->shaders[id.id] = s.bindings;
    impl_->call(9, id.id, uint32_t(s.kind), uint32_t(s.bindings.size()));
    impl_->h.bytes(std::as_bytes(std::span(s.spirv)));
    return true;
}
bool NullGpu::create_query(QueryId id, QueryType t) { impl_->call(10, id.id, uint32_t(t)); return true; }
void NullGpu::destroy(ObjectKind::Value kind, uint32_t id) {
    impl_->call(11, uint32_t(kind), id);
    if (kind == ObjectKind::Resource) impl_->resources.erase(id);
    if (kind == ObjectKind::Shader) impl_->shaders.erase(id);
}

void NullGpu::draw(const PipelineState& s, uint32_t, const DrawArgs& a) { ++impl_->draws; impl_->call(20, a.count, a.instances, a.first, a.first_instance, a.base_vertex, a.indexed); impl_->state(s); }
void NullGpu::draw_indirect(const PipelineState& s, uint32_t, ResourceId r, uint32_t offset, bool indexed) { ++impl_->draws; impl_->call(21, r.id, offset, indexed); impl_->state(s); }
void NullGpu::dispatch(const PipelineState& s, uint32_t, uint32_t x, uint32_t y, uint32_t z) { impl_->call(22, x, y, z); impl_->stage(s, Stage::Compute); }
void NullGpu::dispatch_indirect(const PipelineState& s, uint32_t, ResourceId r, uint32_t offset) { impl_->call(23, r.id, offset); impl_->stage(s, Stage::Compute); }
void NullGpu::clear_color(ViewId v, const std::array<float, 4>& c) { impl_->call(24, v.id, c[0], c[1], c[2], c[3]); }
void NullGpu::clear_storage(ViewId v, const std::array<uint32_t, 4>& c, bool f) { impl_->call(25, v.id, c[0], c[1], c[2], c[3], f); }
void NullGpu::clear_depth(ViewId v, uint32_t flags, float d, uint8_t s) { impl_->call(26, v.id, flags, d, s); }

Mapped NullGpu::map(ResourceId r, uint32_t sub, MapType t, bool no_wait) {
    impl_->call(30, r.id, sub, uint32_t(t), no_wait);
    SubresourceLayout l;
    const std::span<std::byte> b = impl_->part(r, sub, l);
    return {b, l.row_pitch, l.slice_pitch};
}
void NullGpu::unmap(ResourceId r, uint32_t sub) {   // what was written is part of the run
    impl_->call(31, r.id, sub);
    SubresourceLayout l;
    impl_->h.bytes(impl_->part(r, sub, l));
}
void NullGpu::update(ResourceId r, uint32_t sub, const Box* box, const SubresourceData& d) {
    impl_->call(32, r.id, sub, box != nullptr, d.row_pitch, d.slice_pitch);
    if (box) impl_->h.add(box->left, box->top, box->front, box->right, box->bottom, box->back);
    impl_->h.bytes(d.bytes);
    impl_->fill(r, sub, box, d);
}
void NullGpu::copy_resource(ResourceId d, ResourceId s) {
    impl_->call(33, d.id, s.id);
    Object *to = impl_->get(d), *from = impl_->get(s);
    if (to && from && to->memory.size() == from->memory.size()) std::copy(from->memory.begin(), from->memory.end(), to->memory.begin());
}
void NullGpu::copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* box) {
    impl_->call(34, d.id, ds, x, y, z, s.id, ss, box != nullptr);
    if (box) impl_->h.add(box->left, box->top, box->front, box->right, box->bottom, box->back);
    SubresourceLayout l;
    const std::span<std::byte> from = impl_->part(s, ss, l);
    if (from.empty()) return;
    const ResourceDesc& sd = impl_->resources.at(s.id).desc;
    const FormatInfo f = format_info(sd.format);
    const Box b = box ? *box : Box{0, 0, 0, l.width, l.height, l.depth};
    const size_t at = sd.kind == ResourceKind::Buffer ? b.left : size_t(b.front) * l.slice_pitch + size_t(b.top / f.block) * l.row_pitch + size_t(b.left / f.block) * f.bytes;
    if (at >= from.size()) return;
    const std::vector<std::byte> copy(from.begin() + ptrdiff_t(at), from.end());   // source and destination can be the same resource
    const Box to{x, y, z, x + b.right - b.left, y + b.bottom - b.top, z + b.back - b.front};
    impl_->fill(d, ds, &to, {copy, l.row_pitch, l.slice_pitch});
}
void NullGpu::copy_counter(ResourceId d, uint32_t offset, ViewId v) { impl_->call(35, d.id, offset, v.id); }
void NullGpu::set_counter(ViewId v, uint32_t value) { impl_->call(36, v.id, value); }
void NullGpu::resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) { impl_->call(37, d.id, ds, s.id, ss, uint32_t(f)); }
void NullGpu::generate_mips(ViewId v) { impl_->call(38, v.id); }

void NullGpu::begin_query(QueryId q) { impl_->call(40, q.id); impl_->queries[q.id] = impl_->draws; }
void NullGpu::end_query(QueryId q) { impl_->call(41, q.id); impl_->queries[q.id] = impl_->draws - impl_->queries[q.id]; }
bool NullGpu::query_result(QueryId q, std::span<std::byte> out) {
    const uint64_t n = impl_->queries.contains(q.id) ? impl_->queries[q.id] : 0;
    std::fill(out.begin(), out.end(), std::byte{0});
    std::memcpy(out.data(), &n, std::min(out.size(), sizeof n));
    return true;
}
uint64_t NullGpu::insert_fence() { impl_->call(42); ++impl_->fence; if (impl_->automatic) finish_fences(); return impl_->fence; }
bool NullGpu::fence_done(uint64_t f) { return f <= impl_->done; }
void NullGpu::wait_fence(uint64_t f) { impl_->call(43); if (f > impl_->done) finish_fences(); }
void NullGpu::write_when_done(void* where, uint64_t value, uint32_t bytes) { impl_->call(44, value); if (impl_->automatic) store_release(where, value, bytes); else impl_->writes.push_back({where, value, bytes}); }
void NullGpu::flush() { impl_->call(45); }
void NullGpu::present(ResourceId r, uint32_t interval) { impl_->call(46, r.id, interval); if (impl_->automatic) finish_fences(); }

}  // namespace nue::d3d11x
