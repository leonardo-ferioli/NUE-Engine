// State and work. Only what the bound shaders read is pushed, and only when it is not what the list has already.
#include "bgfx/gpu.hpp"
#include <algorithm>
#include <bit>

namespace nue::d3d11x {

void BgfxGpuImpl::forget_state() {
    d3d::clearState(list_);
    shadow_ = {};
    vertex_buffers_ = 0;
    state_known_ = true;
}

// Calls set(first, count) for each run of neighbouring slots whose value changed.
template <class T, size_t N, class Want, class Set> static void push_runs(std::array<T, N>& have, const std::vector<uint8_t>& slots, Want&& want, Set&& set) {
    uint32_t first = 0, count = 0;
    for (const uint8_t slot : slots) {
        if (slot >= N) continue;
        const T v = want(slot);
        if (v == have[slot]) continue;
        have[slot] = v;
        if (count && slot == first + count) { ++count; continue; }
        if (count) set(first, count);
        first = slot; count = 1;
    }
    if (count) set(first, count);
}

void BgfxGpuImpl::push_stage(const PipelineState& s, Stage stage) {
    const StageState& st = s.stage(stage);
    StageShadow& have = shadow_[size_t(stage)];
    const d3d::Stage::Enum to = convert(stage);
    const NativeShader* n = st.shader ? shaders_.get(st.shader.id) : nullptr;
    d3d::Shader* shader = n ? n->shader : nullptr;
    if (have.shader != shader) { d3d::setShader(list_, to, shader); have.shader = shader; }
    if (!shader) return;
    for (const uint8_t slot : n->constants) {
        if (slot >= kConstantBuffers) continue;
        const ConstantRange& c = st.constants[slot];
        ConstantSlot v;
        if (const NativeResource* r = c.buffer ? resources_.get(c.buffer.id) : nullptr; r && r->buffer && c.count && uint64_t(c.first) * 16 < r->desc.width) {
            v = {r->buffer, c.first * 16, std::min(std::min(c.count, 4096u) * 16, r->desc.width - c.first * 16)};
        }
        if (v == have.constants[slot]) continue;
        have.constants[slot] = v;
        d3d::setConstantBuffer(list_, to, slot, v.buffer, v.offset, v.buffer ? v.size : d3d::kWholeSize);
    }
    push_runs(have.resources, n->resources, [&](uint32_t i) { return value(views_, st.resources[i]); }, [&](uint32_t first, uint32_t count) { d3d::setTextures(list_, to, first, count, &have.resources[first]); });
    push_runs(have.samplers, n->samplers, [&](uint32_t i) { return value(samplers_, st.samplers[i]); }, [&](uint32_t first, uint32_t count) { d3d::setSamplers(list_, to, first, count, &have.samplers[first]); });
}

void BgfxGpuImpl::push_storage(const std::array<ViewId, kStorageViews>& views, bool compute) {
    std::array<d3d::View*, kStorageViews> v{};
    std::array<uint32_t, kStorageViews> counters;
    counters.fill(UINT32_MAX);
    for (size_t i = 0; i < kStorageViews; ++i) {
        v[i] = value(views_, views[i]);
        if (const auto it = counters_.find(views[i].id); v[i] && it != counters_.end()) { counters[i] = it->second; counters_.erase(it); }
    }
    d3d::setStorage(list_, compute, 0, kStorageViews, v.data(), counters.data());
}

void BgfxGpuImpl::push_graphics(const PipelineState& s, uint32_t dirty) {
    for (const Stage st : {Stage::Vertex, Stage::Hull, Stage::Domain, Stage::Geometry, Stage::Pixel}) if (dirty & DirtyStage << uint32_t(st)) push_stage(s, st);
    if (dirty & DirtyPixelStorage) push_storage(s.pixel_storage, false);
    if (dirty & DirtyTargets) {
        std::array<d3d::View*, kTargets> t{};
        uint32_t n = 0;
        for (uint32_t i = 0; i < kTargets; ++i) if ((t[i] = value(views_, s.targets[i]))) n = i + 1;
        d3d::setTargets(list_, n, t.data(), value(views_, s.depth_target));
    }
    if (dirty & DirtyVertexInput) {
        d3d::setInputLayout(list_, value(layouts_, s.layout));
        std::array<d3d::Buffer*, kVertexBuffers> b{};
        std::array<uint32_t, kVertexBuffers> strides{}, offsets{};
        uint32_t n = 0;
        for (uint32_t i = 0; i < kVertexBuffers; ++i) {
            if (!(b[i] = buffer(s.vertex_buffers[i].buffer))) continue;
            strides[i] = s.vertex_buffers[i].stride; offsets[i] = s.vertex_buffers[i].offset; n = i + 1;
        }
        const uint32_t count = std::min(std::max(n, vertex_buffers_), caps_.maxVertexStreams);
        if (count) d3d::setVertexBuffers(list_, 0, count, b.data(), strides.data(), offsets.data());
        vertex_buffers_ = n;
        d3d::setIndexBuffer(list_, buffer(s.index_buffer), s.index_offset, s.index_size == IndexSize::Bits32);
    }
    if (dirty & DirtyFixed) {
        d3d::Topology::Enum t = d3d::Topology::TriangleList;
        convert(s.topology, t);
        d3d::setTopology(list_, t);
        d3d::setBlendState(list_, value(blends_, s.blend), s.blend_factor.data(), s.sample_mask);
        d3d::setDepthState(list_, value(depths_, s.depth), uint8_t(s.stencil_ref));
        d3d::setRasterState(list_, value(rasters_, s.raster));
    }
    if (dirty & DirtyViewports) {
        std::array<d3d::Viewport, kViewports> v;
        std::array<d3d::ScissorRect, kViewports> r;
        for (uint32_t i = 0; i < s.viewport_count; ++i) { const Viewport& a = s.viewports[i]; v[i] = {a.x, a.y, a.width, a.height, a.min_depth, a.max_depth}; }
        for (uint32_t i = 0; i < s.scissor_count; ++i) { const Rect& a = s.scissors[i]; r[i] = {a.left, a.top, a.right, a.bottom}; }
        d3d::setViewports(list_, s.viewport_count, v.data());
        d3d::setScissors(list_, s.scissor_count, r.data());
    }
}
void BgfxGpuImpl::push_compute(const PipelineState& s, uint32_t dirty) {
    if (dirty & DirtyStage << uint32_t(Stage::Compute)) push_stage(s, Stage::Compute);
    if (dirty & DirtyComputeStorage) push_storage(s.compute_storage, true);
}

uint32_t BgfxGpuImpl::refresh(const PipelineState& s, uint32_t dirty) {
    if (state_known_) return dirty;
    forget_state();
    push_graphics(s, DirtyAll);
    push_compute(s, DirtyAll);
    return 0;
}

void BgfxGpuImpl::draw(const PipelineState& s, uint32_t dirty, const DrawArgs& a) {
    push_graphics(s, refresh(s, dirty)); ++draws_;
    if (a.indexed) d3d::drawIndexed(work(), a.count, a.first, a.base_vertex, a.instances, a.first_instance);
    else d3d::draw(work(), a.count, a.first, a.instances, a.first_instance);
}
void BgfxGpuImpl::draw_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset, bool indexed) {
    d3d::Buffer* b = buffer(args);
    push_graphics(s, refresh(s, dirty)); ++draws_;
    if (!b) return;
    if (indexed) d3d::drawIndexedIndirect(work(), b, offset);
    else d3d::drawIndirect(work(), b, offset);
}
void BgfxGpuImpl::dispatch(const PipelineState& s, uint32_t dirty, uint32_t x, uint32_t y, uint32_t z) { push_compute(s, refresh(s, dirty)); ++draws_; d3d::dispatch(work(), x, y, z); }
void BgfxGpuImpl::dispatch_indirect(const PipelineState& s, uint32_t dirty, ResourceId args, uint32_t offset) {
    push_compute(s, refresh(s, dirty)); ++draws_;
    if (d3d::Buffer* b = buffer(args)) d3d::dispatchIndirect(work(), b, offset);
}

void BgfxGpuImpl::clear_color(ViewId v, const std::array<float, 4>& c) { if (d3d::View* p = value(views_, v)) d3d::clearColor(work(), p, c.data()); }
void BgfxGpuImpl::clear_storage(ViewId v, const std::array<uint32_t, 4>& c, bool is_float) {
    d3d::View* p = value(views_, v);
    if (!p) return;
    if (is_float) d3d::clearStorageFloat(work(), p, std::bit_cast<std::array<float, 4>>(c).data());
    else d3d::clearStorageUint(work(), p, c.data());
}
void BgfxGpuImpl::clear_depth(ViewId v, uint32_t flags, float depth, uint8_t stencil) { if (d3d::View* p = value(views_, v)) d3d::clearDepth(work(), p, flags, depth, stencil); }

}  // namespace nue::d3d11x
