// A texture of the CPU device: its levels, and how the pixels of every format become four floats and come back.
#pragma once

#include "nue_legacy/raster/device.hpp"
#include "numbers.hpp"

#include <cstddef>
#include <vector>

namespace nue::legacy::raster::software {

// What nobody has written: every byte of a new texture, and of an attachment that a pass begins with Load::discard. It is no pattern of a picture, so a layer that counts on zeros is found here and not on
// somebody's graphics card.
inline constexpr uint8_t kUnwritten = 0xCD;

struct Surface {
    struct Level { uint32_t width = 0, height = 0; size_t offset = 0; };

    TextureDesc desc;
    std::vector<Level> levels;
    std::vector<uint8_t> bytes;

    explicit Surface(const TextureDesc& description);

    uint32_t pixel_bytes() const { return bytes_per_pixel(desc.format); }
    uint8_t* at(uint32_t level, uint32_t x, uint32_t y) { return bytes.data() + levels[level].offset + (size_t(y) * levels[level].width + x) * pixel_bytes(); }
    const uint8_t* at(uint32_t level, uint32_t x, uint32_t y) const { return const_cast<Surface*>(this)->at(level, x, y); }

    // The formats with colours. A channel that a format does not have reads as 0, alpha as 1, and is not written.
    Four load(uint32_t level, uint32_t x, uint32_t y) const;
    void store(uint32_t x, uint32_t y, const Four& color, uint8_t channels = 0xF);           // level 0; bit 0 of `channels`: red

    // Format::depth: one word of 32 bits for a pixel, depth in the low 24 (0xFFFFFF is 1), stencil in the high 8. read_back gives the same words.
    uint32_t depth_word(uint32_t x, uint32_t y) const;
    void set_depth_word(uint32_t x, uint32_t y, uint32_t word);
};

inline constexpr uint32_t kDepthTop = 0xFFFFFF;

// The number of levels down to 1 x 1.
uint32_t full_chain(uint32_t width, uint32_t height);
inline bool holds_only_0_to_1(Format format) { return format != Format::rgba16f; }

}  // namespace nue::legacy::raster::software
