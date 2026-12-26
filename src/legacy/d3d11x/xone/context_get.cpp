#include "xone/context.hpp"
#include <algorithm>

namespace nue::d3d11x::xone {

template <class A> static void give(const A& pins, uint32_t first, uint32_t n, void** out) {
    if (out) for (uint32_t i = 0; i < n; ++i) out[i] = first + i < pins.size() ? pins[first + i].share() : nullptr;
}
void ContextObject::PSGetShaderResources(uint32_t first, uint32_t n, void** out) { give(pixel_resources_, first, n, out); }
void ContextObject::PSGetSamplers(uint32_t first, uint32_t n, void** out) { give(pixel_samplers_, first, n, out); }
void ContextObject::get_shader(Stage s, void** out, uint32_t* count) { if (out) *out = shaders_[size_t(s)].share(); if (count) *count = 0; }
void ContextObject::OMGetRenderTargets(uint32_t n, void** targets, void** depth) { give(targets_, 0, n, targets); if (depth) *depth = depth_view_.share(); }
void ContextObject::OMGetBlendState(void** s, float* factor, uint32_t* mask) {
    if (s) *s = blend_.share();
    if (factor) std::copy(blend_factor_.begin(), blend_factor_.end(), factor);
    if (mask) *mask = sample_mask_;
}
void ContextObject::OMGetDepthStencilState(void** s, uint32_t* reference) { if (s) *s = depth_.share(); if (reference) *reference = stencil_reference_; }
template <class T> static void give_values(const T& values, uint32_t count, uint32_t* n, typename T::value_type* out) {
    if (!n) return;
    if (out) for (uint32_t i = 0; i < *n; ++i) out[i] = i < count ? values[i] : typename T::value_type{};
    *n = count;
}
void ContextObject::RSGetViewports(uint32_t* n, Viewport* out) { give_values(viewports_, viewport_count_, n, out); }
void ContextObject::RSGetScissorRects(uint32_t* n, Rect* out) { give_values(scissors_, scissor_count_, n, out); }

}  // namespace nue::d3d11x::xone
