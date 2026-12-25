// Direct3D 11 descriptions -> the ones of <bgfx/nue_d3d.h>. No state, no calls into bgfx.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include <bgfx/nue_d3d.h>

namespace nue::d3d11x {
namespace d3d = ::bgfx::nue::d3d;

struct NativeFormat { d3d::Format::Enum format = d3d::Format::Unknown; std::array<uint8_t, 4> swizzle{0, 1, 2, 3}; bool stencil = false; };
NativeFormat native_format(Format f);                           // views and vertex elements
d3d::Format::Enum storage_format(Format f, bool depth);         // what a texture is made of: typeless formats become one that all their views can share

d3d::TextureDesc convert(const ResourceDesc& d);
uint32_t buffer_use(const ResourceDesc& d);
d3d::ViewDesc convert(const ViewDesc& v, const ResourceDesc& r);
d3d::SamplerDesc convert(const SamplerDesc& d);
d3d::BlendDesc convert(const BlendDesc& d);
d3d::DepthDesc convert(const DepthDesc& d);
d3d::RasterDesc convert(const RasterDesc& d);
d3d::Binding convert(const ShaderBinding& b, uint32_t set);
d3d::Stage::Enum convert(dxbc::ShaderKind k);
d3d::Stage::Enum convert(Stage s);
bool convert(Topology t, d3d::Topology::Enum& out);
}  // namespace nue::d3d11x
