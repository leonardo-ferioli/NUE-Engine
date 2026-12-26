// State: passed on to the layer, and remembered as far as the Get functions need it.
#include "xone/context.hpp"
#include "xone/names.hpp"
#include <algorithm>

namespace nue::d3d11x::xone {

// Title's arrays of objects -> handles. A null array unbinds.
template <class Id, uint32_t N, class T> static std::span<const Id> handles(std::array<Id, N>& out, uint32_t n, T* const* objects) {
    n = std::min(n, N);
    for (uint32_t i = 0; i < n; ++i) out[i] = objects ? handle(objects[i]) : Id{};
    return {out.data(), n};
}

void ContextObject::set_shader(Stage s, Shader* shader) { shaders_[size_t(s)].set(shader); to_->set_shader(s, handle(shader)); }
void ContextObject::set_constants(Stage s, uint32_t first, uint32_t n, Resource* const* b, const uint32_t* from, const uint32_t* count) {
    std::array<ConstantRange, kConstantBuffers> r;
    n = std::min(n, kConstantBuffers);
    for (uint32_t i = 0; i < n; ++i) r[i] = {b ? handle(b[i]) : ResourceId{}, from ? from[i] : 0, count ? count[i] : 4096};
    to_->set_constant_buffers(s, first, {r.data(), n});
}
void ContextObject::set_resources(Stage s, uint32_t first, uint32_t n, View* const* v) {
    std::array<ViewId, kResources> h;
    to_->set_shader_resources(s, first, handles<ViewId, kResources>(h, n, v));
    if (s == Stage::Pixel) for (uint32_t i = 0; i < n && first + i < kResources; ++i) pixel_resources_[first + i].set(v ? v[i] : nullptr);
}
void ContextObject::set_samplers(Stage s, uint32_t first, uint32_t n, Sampler* const* v) {
    std::array<SamplerId, kSamplers> h;
    to_->set_samplers(s, first, handles<SamplerId, kSamplers>(h, n, v));
    if (s == Stage::Pixel) for (uint32_t i = 0; i < n && first + i < kSamplers; ++i) pixel_samplers_[first + i].set(v ? v[i] : nullptr);
}
void ContextObject::CSSetUnorderedAccessViews(uint32_t first, uint32_t n, View* const* v, const uint32_t* counters) {
    std::array<ViewId, kStorageViews> h;
    const auto views = handles<ViewId, kStorageViews>(h, n, v);
    to_->set_unordered_views(Stage::Compute, first, views, counters ? std::span(counters, views.size()) : std::span<const uint32_t>());
}
void ContextObject::IASetVertexBuffers(uint32_t first, uint32_t n, Resource* const* b, const uint32_t* strides, const uint32_t* offsets) {
    std::array<VertexBuffer, kVertexBuffers> v;
    n = std::min(n, kVertexBuffers);
    for (uint32_t i = 0; i < n; ++i) v[i] = {b ? handle(b[i]) : ResourceId{}, strides ? strides[i] : 0, offsets ? offsets[i] : 0};
    to_->set_vertex_buffers(first, {v.data(), n});
}

void ContextObject::OMSetRenderTargets(uint32_t n, View* const* t, View* depth) {
    std::array<ViewId, kTargets> h;
    to_->set_render_targets(handles<ViewId, kTargets>(h, n, t), handle(depth));
    for (uint32_t i = 0; i < kTargets; ++i) targets_[i].set(i < n && t ? t[i] : nullptr);
    depth_view_.set(depth);
    if (std::exchange(pixel_storage_, false)) to_->set_unordered_views(Stage::Pixel, 0, std::array<ViewId, kStorageViews>{}, {});
}
void ContextObject::OMSetRenderTargetsAndUnorderedAccessViews(uint32_t n, View* const* t, View* depth, uint32_t first, uint32_t views, View* const* v, const uint32_t* counters) {
    if (n != kAll) OMSetRenderTargets(n, t, depth);                    // kAll: keep the targets
    if (views == kAll) return;
    std::array<ViewId, kStorageViews> h;
    const auto s = handles<ViewId, kStorageViews>(h, views, v);
    to_->set_unordered_views(Stage::Pixel, first, s, counters ? std::span(counters, s.size()) : std::span<const uint32_t>());
    pixel_storage_ = pixel_storage_ || !s.empty();
}
void ContextObject::OMSetBlendState(BlendState* s, const float* factor, uint32_t mask) {
    blend_.set(s);
    if (factor) std::copy_n(factor, 4, blend_factor_.begin()); else blend_factor_ = {1, 1, 1, 1};
    sample_mask_ = mask;
    to_->set_blend(handle(s), blend_factor_, mask);
}
void ContextObject::OMSetDepthStencilState(DepthState* s, uint32_t reference) { depth_.set(s); stencil_reference_ = reference; to_->set_depth(handle(s), reference); }
void ContextObject::RSSetState(RasterState* s) { raster_.set(s); to_->set_raster(handle(s)); }
void ContextObject::RSSetViewports(uint32_t n, const Viewport* v) {
    viewport_count_ = v ? std::min(n, kViewports) : 0;
    std::copy_n(v, viewport_count_, viewports_.begin());
    to_->set_viewports({viewports_.data(), viewport_count_});
}
void ContextObject::RSSetScissorRects(uint32_t n, const Rect* r) {
    scissor_count_ = r ? std::min(n, kViewports) : 0;
    std::copy_n(r, scissor_count_, scissors_.begin());
    to_->set_scissors({scissors_.data(), scissor_count_});
}

void ContextObject::forget() {
    for (auto& s : shaders_) s.set(nullptr);
    for (auto& v : pixel_resources_) v.set(nullptr);
    for (auto& s : pixel_samplers_) s.set(nullptr);
    for (auto& t : targets_) t.set(nullptr);
    depth_view_.set(nullptr); blend_.set(nullptr); depth_.set(nullptr); raster_.set(nullptr);
    blend_factor_ = {1, 1, 1, 1}; sample_mask_ = 0xffffffff;
    stencil_reference_ = viewport_count_ = scissor_count_ = topology_ = 0;
    pixel_storage_ = false;
}
void ContextObject::ClearState() { forget(); to_->clear_state(); }

// The headers write AMD's primitive type (VGT_PRIMITIVE_TYPE) at the top of a word of the object.
void ContextObject::topology() {
    static constexpr Topology kTypes[] = {Topology::Undefined, Topology::PointList, Topology::LineList, Topology::LineStrip, Topology::TriangleList, Topology::Undefined, Topology::TriangleStrip,
                                          Topology::Undefined, Topology::Undefined, Topology::Undefined, Topology::LineListAdj, Topology::LineStripAdj, Topology::TriangleListAdj, Topology::TriangleStripAdj};
    const uint32_t type = at<uint32_t>(0x174) >> 9 & 63;
    if (type == topology_) return;
    topology_ = type;
    if (type >= std::size(kTypes) || (type && kTypes[type] == Topology::Undefined)) return not_done(keep("primitive type " + std::to_string(type)));
    to_->set_topology(kTypes[type]);
}

// Bindings that inline code of the headers sends one by one: { u32 what, u64 object, u64 extra } without padding.
//   what = kind << 24 | stage << 16 | slot << 8 | 1       stages: 0 to 5 as Stage, 6 the input assembler       extra: stride << 48 | offset of a vertex buffer
void ContextObject::SetFastResources(const uint8_t* p, const uint8_t* end) {
    for (; p + 20 <= end; p += 20) {
        uint32_t what; void* object; uint64_t extra;
        std::memcpy(&what, p, 4); std::memcpy(&object, p + 4, 8); std::memcpy(&extra, p + 12, 8);
        const uint32_t kind = what >> 24, stage = what >> 16 & 255, slot = what >> 8 & 255;
        if (kind == 0x91 && stage == 6) {
            Resource* b = static_cast<Resource*>(static_cast<Child*>(object));
            const VertexBuffer v{handle(b), uint32_t(extra >> 48), uint32_t(extra)};
            to_->set_vertex_buffers(slot, {&v, 1});
            continue;
        }
        if (stage < kStages && kind == 0x80) { View* v = static_cast<View*>(static_cast<Child*>(object)); set_resources(Stage(stage), slot, 1, &v); continue; }
        if (stage < kStages && kind == 0x90) { Resource* b = static_cast<Resource*>(static_cast<Child*>(object)); const uint32_t from = uint32_t(extra) / 16; set_constants(Stage(stage), slot, 1, &b, &from, nullptr); continue; }
        if (stage < kStages && kind == 0xa0) { Sampler* s = static_cast<Sampler*>(static_cast<Child*>(object)); set_samplers(Stage(stage), slot, 1, &s); continue; }
        not_done(keep("SetFastResources with operation " + std::to_string(what)));
    }
}

void ContextObject::inherit(BindingClass what, uint32_t stage, uint32_t slot, uint32_t from_stage, uint32_t from_slot) {
    if (stage >= kStages || from_stage >= kStages) return not_done("inheriting from a stage that does not exist");
    to_->inherit(what, Stage(stage), slot, Stage(from_stage), from_slot);
}

}  // namespace nue::d3d11x::xone
