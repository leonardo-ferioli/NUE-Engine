#include "device/immediate.hpp"
#include <algorithm>
#include <utility>

namespace nue::d3d11x {

static uint32_t dirty_stage(Stage s) { return DirtyStage << uint32_t(s); }
static constexpr uint32_t kComputeBits = DirtyStage << uint32_t(Stage::Compute) | DirtyComputeStorage;   // the bits a dispatch clears, and a draw leaves
static bool empty_box(const Box* b) { return b && (b->left >= b->right || b->top >= b->bottom || b->front >= b->back); }

// Values past the last slot are dropped, as the runtime does. Setting what is already there does not make the state dirty.
template <class A, class B> void ImmediateContext::bind(A& slots, uint32_t first, std::span<const B> values, uint32_t dirty) {
    for (size_t i = 0; i < values.size(); ++i) {
        if (first + i >= slots.size()) return reject();
        if (!(slots[first + i] == values[i])) { change(dirty); slots[first + i] = values[i]; }
    }
}

// ---- state
void ImmediateContext::set_shader(Stage s, ShaderId id) { if (s_.stage(s).shader != id) { change(dirty_stage(s)); s_.stage(s).shader = id; } }
void ImmediateContext::set_constant_buffers(Stage s, uint32_t first, std::span<const ConstantRange> b) { bind(s_.stage(s).constants, first, b, dirty_stage(s)); }
void ImmediateContext::set_shader_resources(Stage s, uint32_t first, std::span<const ViewId> v) { bind(s_.stage(s).resources, first, v, dirty_stage(s)); }
void ImmediateContext::set_samplers(Stage s, uint32_t first, std::span<const SamplerId> v) { bind(s_.stage(s).samplers, first, v, dirty_stage(s)); }
void ImmediateContext::set_unordered_views(Stage s, uint32_t first, std::span<const ViewId> v, std::span<const uint32_t> counters) {
    if (s == Stage::Compute) bind(s_.compute_storage, first, v, DirtyComputeStorage); else bind(s_.pixel_storage, first, v, DirtyPixelStorage);
    for (size_t i = 0; i < counters.size() && i < v.size(); ++i) if (v[i] && counters[i] != kAll) {
        gpu_.set_counter(v[i], counters[i]);
        dirty_ |= s == Stage::Compute ? DirtyComputeStorage : DirtyPixelStorage;   // the same view bound again with a new counter
    }
}
void ImmediateContext::inherit(BindingClass what, Stage s, uint32_t slot, Stage from, uint32_t from_slot) {
    const StageState& o = caller_stage(from);
    if (what == BindingClass::ConstantBuffer) {
        if (from_slot >= kConstantBuffers) return reject();
        const ConstantRange v = o.constants[from_slot];
        set_constant_buffers(s, slot, {&v, 1});
    } else {
        if (from_slot >= kResources) return reject();
        const ViewId v = o.resources[from_slot];
        set_shader_resources(s, slot, {&v, 1});
    }
}
void ImmediateContext::set_input_layout(LayoutId l) { if (s_.layout != l) { change(DirtyVertexInput); s_.layout = l; } }
void ImmediateContext::set_vertex_buffers(uint32_t first, std::span<const VertexBuffer> b) { bind(s_.vertex_buffers, first, b, DirtyVertexInput); }
void ImmediateContext::set_index_buffer(ResourceId r, IndexSize size, uint32_t offset) { change(DirtyVertexInput); s_.index_buffer = r; s_.index_size = size; s_.index_offset = offset; }
void ImmediateContext::set_topology(Topology t) { if (s_.topology != t) { change(DirtyFixed); s_.topology = t; } }
void ImmediateContext::set_render_targets(std::span<const ViewId> t, ViewId depth) {
    if (fixed_targets_) return;
    if (t.size() > kTargets) reject();
    for (size_t i = 0; i < kTargets; ++i) {
        const ViewId v = i < t.size() ? t[i] : ViewId{};
        if (s_.targets[i] != v) { change(DirtyTargets); s_.targets[i] = v; }
    }
    if (s_.depth_target != depth) { change(DirtyTargets); s_.depth_target = depth; }
}
void ImmediateContext::set_blend(BlendId b, const std::array<float, 4>& f, uint32_t mask) { change(DirtyFixed); s_.blend = b; s_.blend_factor = f; s_.sample_mask = mask; }
void ImmediateContext::set_depth(DepthId d, uint32_t ref) { change(DirtyFixed); s_.depth = d; s_.stencil_ref = ref; }
void ImmediateContext::set_raster(RasterId r) { if (s_.raster != r) { change(DirtyFixed); s_.raster = r; } }
void ImmediateContext::set_viewports(std::span<const Viewport> v) {
    change(DirtyViewports);
    s_.viewport_count = uint32_t(std::min<size_t>(v.size(), kViewports));
    for (uint32_t i = 0; i < kViewports; ++i) s_.viewports[i] = i < s_.viewport_count ? v[i] : Viewport{};
}
void ImmediateContext::set_scissors(std::span<const Rect> v) {
    change(DirtyViewports);
    s_.scissor_count = uint32_t(std::min<size_t>(v.size(), kViewports));
    for (uint32_t i = 0; i < kViewports; ++i) s_.scissors[i] = i < s_.scissor_count ? v[i] : Rect{};
}
void ImmediateContext::clear_state() {
    change(DirtyAll);
    PipelineState fresh;
    if (fixed_targets_) { fresh.targets = s_.targets; fresh.depth_target = s_.depth_target; }   // the list could not set them again
    s_ = fresh;
}

// ---- work. A draw without a vertex shader or a topology does nothing in Direct3D; the renderer never sees it.
bool ImmediateContext::ready_to_draw() { if (s_.stage(Stage::Vertex).shader && s_.topology != Topology::Undefined) return true; reject(); return false; }
void ImmediateContext::draw(const DrawArgs& a) {
    if (!a.count || !a.instances || !ready_to_draw()) return;
    if (a.indexed && !s_.index_buffer) return reject();
    ++counters_.draws;
    gpu_.draw(s_, dirty_, a);
    dirty_ &= kComputeBits;
}
void ImmediateContext::draw_indirect(ResourceId r, uint32_t offset, bool indexed) {
    if (!r || (indexed && !s_.index_buffer)) return reject();
    if (!ready_to_draw()) return;
    ++counters_.draws;
    gpu_.draw_indirect(s_, dirty_, r, offset, indexed);
    dirty_ &= kComputeBits;
}
void ImmediateContext::dispatch(uint32_t x, uint32_t y, uint32_t z) {
    if (!x || !y || !z) return;
    if (!s_.stage(Stage::Compute).shader) return reject();
    ++counters_.dispatches;
    gpu_.dispatch(s_, dirty_, x, y, z);
    dirty_ &= ~kComputeBits;
}
void ImmediateContext::dispatch_indirect(ResourceId r, uint32_t offset) {
    if (!r || !s_.stage(Stage::Compute).shader) return reject();
    ++counters_.dispatches;
    gpu_.dispatch_indirect(s_, dirty_, r, offset);
    dirty_ &= ~kComputeBits;
}

bool ImmediateContext::is_view(ViewId v, ViewKind k) {
    std::shared_lock lock(objects_.mutex);
    const View* x = objects_.views.get(v.id);
    if (x && x->desc.kind == k) return true;
    reject();
    return false;
}
void ImmediateContext::clear_color(ViewId v, const std::array<float, 4>& c) { if (is_view(v, ViewKind::RenderTarget)) gpu_.clear_color(v, c); }
void ImmediateContext::clear_storage(ViewId v, const std::array<uint32_t, 4>& c, bool f) { if (is_view(v, ViewKind::UnorderedAccess)) gpu_.clear_storage(v, c, f); }
void ImmediateContext::clear_depth(ViewId v, uint32_t flags, float d, uint8_t s) { if (is_view(v, ViewKind::DepthStencil)) gpu_.clear_depth(v, flags, d, s); }

// ---- resources
Mapped ImmediateContext::map(ResourceId r, uint32_t sub, MapType t, bool no_wait) {
    {
        std::shared_lock lock(objects_.mutex);
        const ResourceDesc* d = objects_.resources.get(r.id);
        if (!d || sub >= subresource_count(*d)) { reject(); return {}; }
    }
    return gpu_.map(r, sub, t, no_wait);
}
void ImmediateContext::unmap(ResourceId r, uint32_t sub) { if (r) gpu_.unmap(r, sub); }
void ImmediateContext::update(ResourceId r, uint32_t sub, const Box* box, const SubresourceData& data) {
    {
        std::shared_lock lock(objects_.mutex);
        const ResourceDesc* d = objects_.resources.get(r.id);
        if (!d || sub >= subresource_count(*d)) return reject();
    }
    if (!empty_box(box)) gpu_.update(r, sub, box, data);
}
void ImmediateContext::copy_resource(ResourceId d, ResourceId s) { if (!d || !s) return reject(); if (d != s) gpu_.copy_resource(d, s); }
void ImmediateContext::copy_region(ResourceId d, uint32_t ds, uint32_t x, uint32_t y, uint32_t z, ResourceId s, uint32_t ss, const Box* box) {
    if (!d || !s) return reject();
    if (!empty_box(box)) gpu_.copy_region(d, ds, x, y, z, s, ss, box);
}
void ImmediateContext::copy_counter(ResourceId d, uint32_t offset, ViewId v) { if (d && is_view(v, ViewKind::UnorderedAccess)) gpu_.copy_counter(d, offset, v); }
void ImmediateContext::resolve(ResourceId d, uint32_t ds, ResourceId s, uint32_t ss, Format f) { if (!d || !s) return reject(); gpu_.resolve(d, ds, s, ss, f); }
void ImmediateContext::generate_mips(ViewId v) { if (is_view(v, ViewKind::ShaderResource)) gpu_.generate_mips(v); }

// ---- queries, synchronisation, lists
void ImmediateContext::begin_query(QueryId q) { if (q) gpu_.begin_query(q); }
void ImmediateContext::end_query(QueryId q) { if (q) gpu_.end_query(q); }
void ImmediateContext::hint(Hint, uint64_t) { ++counters_.hints; }
void ImmediateContext::write_when_done(void* where, uint64_t value, uint32_t bytes) { if (where && (bytes == 4 || bytes == 8)) gpu_.write_when_done(where, value, bytes); }
void ImmediateContext::flush() { gpu_.flush(); }

// ---- the caller's state
static void copy_parts(PipelineState& to, const PipelineState& from, uint32_t bits) {
    for (uint32_t i = 0; i < kStages; ++i) if (bits & DirtyStage << i) to.stages[i] = from.stages[i];
    if (bits & DirtyPixelStorage) to.pixel_storage = from.pixel_storage;
    if (bits & DirtyComputeStorage) to.compute_storage = from.compute_storage;
    if (bits & DirtyVertexInput) {
        to.layout = from.layout; to.vertex_buffers = from.vertex_buffers;
        to.index_buffer = from.index_buffer; to.index_size = from.index_size; to.index_offset = from.index_offset;
    }
    if (bits & DirtyTargets) { to.targets = from.targets; to.depth_target = from.depth_target; }
    if (bits & DirtyFixed) {
        to.topology = from.topology; to.raster = from.raster; to.depth = from.depth; to.stencil_ref = from.stencil_ref;
        to.blend = from.blend; to.blend_factor = from.blend_factor; to.sample_mask = from.sample_mask;
    }
    if (bits & DirtyViewports) { to.viewports = from.viewports; to.viewport_count = from.viewport_count; to.scissors = from.scissors; to.scissor_count = from.scissor_count; }
}
void ImmediateContext::save(uint32_t bits) {
    Saved& saved = *saved_[depth_ - 1];
    copy_parts(saved.state, s_, bits);
    saved.has |= bits;
}
const StageState& ImmediateContext::caller_stage(Stage s) const {
    return (depth_ && saved_[depth_ - 1]->has & dirty_stage(s) ? saved_[depth_ - 1]->state : s_).stage(s);
}

// A list starts from default state plus what it inherits, and leaves the caller's state (restore) or default state behind. One that continues starts from the
// caller's state and always leaves that.
void ImmediateContext::execute(ListId id, bool restore) {
    std::shared_ptr<const CommandStream> stream;
    {
        std::shared_lock lock(objects_.mutex);
        if (const List* l = objects_.lists.get(id.id)) stream = l->stream;
    }
    if (!stream || depth_ >= kNesting) return reject();
    ++counters_.lists;
    if (!saved_[depth_]) saved_[depth_] = std::make_unique<Saved>();
    Saved& saved = *saved_[depth_++];
    saved.has = 0;
    const ListRules rules = stream->rules;
    const bool fixed = std::exchange(fixed_targets_, !rules.own_targets);
    if (!rules.continues) clear_state();
    if (!replay(stream->bytes, *this)) reject();
    --depth_;
    fixed_targets_ = fixed;
    dirty_ |= saved.has;
    copy_parts(s_, saved.state, saved.has);
    if (!restore && !rules.continues) clear_state();
}

}  // namespace nue::d3d11x
