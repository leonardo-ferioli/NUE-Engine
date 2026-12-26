// Surfaces of the console: sizes, alignments and the tiled layouts of AMD's address library (third_party/addrlib), which games compute with and ship textures in.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"

#include <cstdint>
#include <span>

namespace nue::legacy::wiiu::latte {

struct Surface {                                                 // GX2Surface, native
    uint32_t dim = 1, width = 1, height = 1, depth = 1, mips = 1, format = 0x1A, aa = 0, use = 1;
    uint32_t image_size = 0, image = 0, mip_size = 0, mipmaps = 0, tile_mode = 0, swizzle = 0, alignment = 0, pitch = 0;
    uint32_t mip_offset[13] = {};
};
bool compute(Surface& surface);                                  // GX2CalcSurfaceSizeAndAlignment: fills the sizes, may change tile_mode
struct Level { uint32_t offset, bytes, pitch, height, slices, tile_mode, elements_wide, elements_high, element_bytes; };       // of one mip level; offsets from `image` or `mipmaps`
bool level(const Surface& surface, uint32_t mip, Level& out);
// Between the tiled layout and plain rows, one slice of a level. Elements are texels, or blocks of BC formats.
bool untile(const Surface& surface, uint32_t mip, uint32_t slice, std::span<const uint8_t> tiled, std::span<uint8_t> linear, uint32_t row_pitch);
bool tile(const Surface& surface, uint32_t mip, uint32_t slice, std::span<const uint8_t> linear, uint32_t row_pitch, std::span<uint8_t> tiled);
d3d11x::Format host_format(uint32_t gx2_format, bool depth);     // Unknown: it needs a conversion

}  // namespace nue::legacy::wiiu::latte
