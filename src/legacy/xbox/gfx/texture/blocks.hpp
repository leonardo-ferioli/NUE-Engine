// Compressed textures. The blocks of a flat picture go to the renderer as they are. Those of a volume lie in another order, and a picture that the renderer cannot hold
// compressed is decoded.
#pragma once
#include "texture/format.hpp"

namespace nue::legacy::xbox::gfx::tex {

struct BlockSize { uint32_t width = 0, height = 0, depth = 1; };    // in texels
constexpr uint32_t blocks_of(uint32_t texels) { return (texels + 3) / 4; }

// Where a block begins, counted in blocks. In a volume up to four slices stand together, and the blocks of one place follow each other through them: the order of
// OpenGL's NV_texture_compression_vtc, which the console's pictures of a volume agree with.
size_t block_index(const BlockSize& size, uint32_t across, uint32_t down, uint32_t slice);

// Slice after slice, each one in rows of blocks: what a modern renderer calls a compressed volume. `to` gets as many bytes as `from` has.
void order_blocks(const BlockSize& size, uint32_t bytes_per_block, const uint8_t* from, uint8_t* to);

// Sixteen texels as A8R8G8B8, row after row.
void decode_block(Bits bits, const uint8_t* block, uint32_t* texels);
// The whole picture, or volume in the order above, as rows of width * 4 bytes and slices of `height` rows.
void decode_blocks(const BlockSize& size, Bits bits, const uint8_t* from, uint8_t* to);

}  // namespace nue::legacy::xbox::gfx::tex
