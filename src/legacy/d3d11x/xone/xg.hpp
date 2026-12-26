// xg_x.dll: a title that places textures itself asks here how they are laid out.
#pragma once
#include "nue_legacy/d3d11x/tiling.hpp"
#include "xone/abi.hpp"

namespace nue::d3d11x::xone {

struct LayoutLevelAbi {
    uint64_t bytes, offset, slice_bytes;
    uint32_t pitch_pixels, pitch_bytes, alignment, padded_width, padded_height, padded_slices, width, height, slices, samples, tile_mode, bank_rotation;
};
struct LayoutPlaneAbi { uint32_t kind; uint64_t bytes, offset, alignment; uint32_t element_bytes; LayoutLevelAbi levels[tiling::kMaxLevels]; };
struct LayoutAbi { uint64_t bytes, alignment; uint32_t levels, plane_count; LayoutPlaneAbi planes[3]; };       // a title's own may have room for fewer planes: only the used ones are written
static_assert(sizeof(LayoutLevelAbi) == 72 && sizeof(LayoutPlaneAbi) == 0x460 && offsetof(LayoutAbi, planes) == 0x18 && offsetof(LayoutPlaneAbi, levels) == 0x28);

HResult XGCreateTexture1DComputer(const TiledDescAbi<Texture1DDescAbi>* d, void** out);
HResult XGCreateTexture2DComputer(const TiledDescAbi<Texture2DDescAbi>* d, void** out);
HResult XGCreateTexture3DComputer(const TiledDescAbi<Texture3DDescAbi>* d, void** out);
HResult XGComputeTexture2DLayout(const TiledDescAbi<Texture2DDescAbi>* d, LayoutAbi* out);
HResult XGComputeTexture3DLayout(const TiledDescAbi<Texture3DDescAbi>* d, LayoutAbi* out);
uint32_t XGComputeOptimalTileMode(uint32_t dimension, uint32_t format, uint32_t width, uint32_t height, uint32_t layers_or_depth, uint32_t samples, uint32_t bind, uint32_t);
HResult XGComputeOptimalDepthStencilTileModes(uint32_t format, uint32_t width, uint32_t height, uint32_t layers, uint32_t samples, uint32_t htile, uint32_t* depth, uint32_t* stencil);

}  // namespace nue::d3d11x::xone
