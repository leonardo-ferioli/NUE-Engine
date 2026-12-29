// The formats of raster/types.hpp as textures of bgfx, and the rows of pixels between the two. Not every renderer has each of them, so there is a second choice with more bits; the bytes that a layer
// gives and gets are the same with either.
#pragma once

#include "nue_legacy/raster/types.hpp"

#include <bgfx/bgfx.h>

#include <string>

namespace nue::legacy::raster::gpu {

class Formats {
public:
    // Picks one for each format from what the renderer can do. What is not as it should be goes to `remarks`, a line each.
    void choose(const bgfx::Caps& caps, std::string& remarks);

    bgfx::TextureFormat::Enum of(Format f) const { return chosen_[unsigned(f)]; }
    // From here on the second choice, because the first turned out not to keep what it is given. False when it is in use already, or the renderer has none.
    bool widen(Format f);
    bool drawable(Format f) const { return drawable_[unsigned(f)]; }
    static uint32_t host_bytes(bgfx::TextureFormat::Enum f);   // of one pixel

    // `width` pixels. Format::depth: words with the depth in the low 24 bits and the stencil in the high 8, as rgba8 (depth_words.cpp).
    void to_host(Format f, const uint8_t* from, uint8_t* to, uint32_t width) const;
    void from_host(Format f, const uint8_t* from, uint8_t* to, uint32_t width) const;

private:
    bgfx::TextureFormat::Enum chosen_[unsigned(Format::count)] = {};
    bgfx::TextureFormat::Enum spare_[unsigned(Format::count)] = {};       // Unknown: none
    bool drawable_[unsigned(Format::count)] = {};
};

// Red and blue change places: rgb5a1 has red in the low bits, and what every renderer can draw to (BGR5A1) has blue there.
inline constexpr uint16_t swap_red_and_blue(uint16_t v) { return uint16_t((v & 0x83E0u) | (v & 0x1Fu) << 10 | (v >> 10 & 0x1Fu)); }

}  // namespace nue::legacy::raster::gpu
