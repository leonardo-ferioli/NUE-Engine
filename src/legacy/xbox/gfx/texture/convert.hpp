// Rows of texels as the renderer takes them. Colours become A8R8G8B8 words; a channel with fewer than 8 bits is widened by repeating its highest ones, which is what the
// console's pictures show; a channel that the format does not have is FF.
#pragma once
#include "texture/format.hpp"

namespace nue::legacy::xbox::gfx::tex {

struct RowOptions {
    const uint32_t* palette = nullptr;                              // of Index8: 256 colours, A8R8G8B8
    uint32_t flip = 0;                                              // bits of the A8R8G8B8 word that are inverted: flip_of()
};
// The highest bit of each channel that fragment/texture_view.hpp calls inverted (bit 0 red to bit 3 alpha).
constexpr uint32_t flip_of(uint32_t channels) { return (channels & 1) << 23 | (channels & 2) << 14 | (channels & 4) << 5 | (channels & 8) << 28; }

// `count` texels, of any format but the compressed ones. Neither side has to be aligned. Texels in pairs: `from` is where a pair begins, and the last pair is whole in
// memory even when `count` is odd. `to` gets count times bytes_of(becomes).
void convert_row(Bits bits, const uint8_t* from, uint32_t count, const RowOptions& options, uint8_t* to);

// Whether a row is the same bytes on both sides.
bool same_bytes(Bits bits, const RowOptions& options);

// ---- convert_depth.cpp: a depth as the part of frag::depth_maximum() that it is
float depth24(uint32_t value);                                      // 0 to FFFFFF
float depth_float24(uint32_t value);
float depth_float16(uint32_t value);                                // 0 to FFFF
void convert_depth_row(Bits bits, const uint8_t* from, uint32_t count, uint8_t* to);

}  // namespace nue::legacy::xbox::gfx::tex
