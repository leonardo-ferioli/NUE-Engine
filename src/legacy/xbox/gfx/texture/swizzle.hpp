// The order in which the chip keeps textures and targets whose sizes are powers of two: the bits of x, y and z take turns from the lowest on, x first, and a dimension
// that has no more bits leaves its turn to the others (Morton order). Textures are read this way, targets both ways. A cube is six pictures, one after the other.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx {

struct SwizzleMasks { uint32_t x = 0, y = 0, z = 0; };                      // which bits of a pixel's number come from each coordinate
SwizzleMasks swizzle_masks(uint32_t width, uint32_t height, uint32_t depth = 1);
// The number of a pixel: its bytes begin at number * bytes_per_pixel.
uint32_t swizzled_index(const SwizzleMasks& masks, uint32_t x, uint32_t y, uint32_t z = 0);

struct SwizzleSize { uint32_t width = 0, height = 0, depth = 1, bytes_per_pixel = 4; };       // width, height and depth are powers of two; 1, 2, 4 or 8 bytes
// `rows`: the picture in rows of `row_pitch` bytes and slices of `slice_pitch`. The swizzled side is width * height * depth * bytes_per_pixel bytes in one piece.
void unswizzle(const SwizzleSize& size, const uint8_t* swizzled, uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch);
void swizzle(const SwizzleSize& size, const uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch, uint8_t* swizzled);

}  // namespace nue::legacy::xbox::gfx
