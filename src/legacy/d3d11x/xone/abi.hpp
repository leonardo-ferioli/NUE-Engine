// The structures the title passes. The first part of each is the public one of Direct3D 11 and DXGI; the fields after it are the console's, as titles fill them.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"
#include "nue_legacy/xone/com.hpp"

namespace nue::d3d11x::xone {
namespace abi = nue::legacy::xone;
using abi::Guid;
using abi::HResult;

struct BufferDescAbi { uint32_t bytes, usage, bind, cpu, misc, stride, esram_offset, esram_bytes; };
struct Texture1DDescAbi { uint32_t width, mips, layers, format, usage, bind, cpu, misc, esram_offset, esram_bytes; };
struct Texture2DDescAbi { uint32_t width, height, mips, layers, format, samples, quality, usage, bind, cpu, misc, esram_offset, esram_bytes; };
struct Texture3DDescAbi { uint32_t width, height, depth, mips, format, usage, bind, cpu, misc, esram_offset, esram_bytes; };
template <class D> struct TiledDescAbi { D d; uint32_t tile_mode, pitch; };                 // what xg_x.dll takes
static_assert(sizeof(Texture2DDescAbi) == 0x34 && sizeof(TiledDescAbi<Texture1DDescAbi>) == 0x30 && sizeof(TiledDescAbi<Texture3DDescAbi>) == 0x34);

struct SubresourceDataAbi { const std::byte* data; uint32_t row_pitch, slice_pitch; };
struct MappedAbi { void* data; uint32_t row_pitch, slice_pitch; };
struct ViewDescAbi { uint32_t format, dim, a[4]; };                                         // shader resource, unordered access and render target views
struct DepthViewDescAbi { uint32_t format, dim, flags, a[3]; };
struct InputElementAbi { const char* semantic; uint32_t index, format, slot, offset, per_instance, step; };
struct TargetBlendAbi { uint32_t enable, src, dst, op, src_alpha, dst_alpha, op_alpha; uint8_t mask, zero[3]; };
struct BlendDescAbi { uint32_t alpha_to_coverage, independent; TargetBlendAbi targets[8]; };
struct StencilFaceAbi { uint32_t fail, depth_fail, pass, comparison; };
struct DepthDescAbi { uint32_t depth, write, comparison, stencil; uint8_t read_mask, write_mask, zero[2]; StencilFaceAbi front, back; };
struct RasterDescAbi { uint32_t fill, cull, front_ccw; int32_t bias; float bias_clamp, slope_bias; uint32_t clip, scissor, multisample, line_aa; };
struct SamplerDescAbi { uint32_t filter, u, v, w; float mip_bias; uint32_t anisotropy, comparison; float border[4], min_lod, max_lod; };
struct QueryDescAbi { uint32_t type, flags; };
struct SwapChainDescAbi { uint32_t width, height, format, stereo, samples, quality, usage, buffers, scaling, effect, alpha, flags; };
static_assert(sizeof(BlendDescAbi) == 264 && sizeof(DepthDescAbi) == 52 && sizeof(RasterDescAbi) == 40 && sizeof(SamplerDescAbi) == 52 && sizeof(InputElementAbi) == 32);

// ---- structures of the title <-> descriptions of the layer (convert.cpp)
ResourceDesc convert(const BufferDescAbi&);
ResourceDesc convert(const Texture1DDescAbi&);
ResourceDesc convert(const Texture2DDescAbi&);
ResourceDesc convert(const Texture3DDescAbi&);
bool convert(ViewKind kind, const void* desc, const ResourceDesc& resource, ViewDesc& out);
void describe(const ViewDesc& v, ViewDescAbi& out);          // the other way, for GetDesc
// What GetDesc answers where the title left something for Direct3D to fill in.
BufferDescAbi resolved(BufferDescAbi);
Texture1DDescAbi resolved(Texture1DDescAbi);
Texture2DDescAbi resolved(Texture2DDescAbi);
Texture3DDescAbi resolved(Texture3DDescAbi);
BlendDescAbi resolved(BlendDescAbi);
inline const DepthDescAbi& resolved(const DepthDescAbi& d) { return d; }
inline const RasterDescAbi& resolved(const RasterDescAbi& d) { return d; }
BlendDesc convert(const BlendDescAbi&);
DepthDesc convert(const DepthDescAbi&);
RasterDesc convert(const RasterDescAbi&);
SamplerDesc convert(const SamplerDescAbi&);

// The 16 bytes that describe a sampler to the GPU (AMD's public "Sea Islands" register reference, SQ_IMG_SAMP_WORD0..3). Titles read, change and give them back.
struct RawSampler { uint32_t word[4]; };
RawSampler encode(const SamplerDesc&);
SamplerDesc decode(const RawSampler&);

}  // namespace nue::d3d11x::xone
