#include "texture/layout.hpp"

#include "texture/blocks.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::xbox::gfx::tex {
namespace {

// Every level has its own border, so none is narrower than 16 texels: 4, up to 8 of picture, 4. That level 0 is laid out so is measured; that the smaller ones are
// follows from it and nobody has measured it.
uint32_t stored(uint32_t size, uint32_t level, bool border) {
    size = std::max(size >> level, 1u);
    return border ? std::max(2 * size, 16u) : size;
}

// How many levels the sampler can reach. What lies behind them in memory may be something else, whose changes would be taken for the texture's.
uint32_t reachable_levels(uint32_t control) {
    const uint32_t most = control >> 6 & 0xFFF;                     // 4.8
    return (most + 0xFF) / 0x100 + 1;
}

uint64_t level_bytes(const ColorFormat& f, const Level& l) {
    if (f.layout == Layout::Compressed) return uint64_t(blocks_of(l.width)) * blocks_of(l.height) * l.depth * f.bytes;
    return uint64_t(l.width) * l.height * l.depth * f.bytes;
}

Problem rows(const KelvinState& s, unsigned stage, TextureLayout& t) {
    if (t.shape != frag::Shape::Flat) return Problem::RowsNotFlat;
    const uint32_t rectangle = s.texture(stage, kTextureImageRect);
    Level& l = t.level[0];
    l.width = std::max(rectangle >> 16, 1u);
    l.height = std::max(rectangle & 0xFFFF, 1u);
    t.pitch = s.texture(stage, kTextureControl1) >> 16;
    // The last row is not longer than its texels, however far apart the rows are.
    const uint32_t row = (in_pairs(t.format->bits) ? (l.width + 1) / 2 * 2 : l.width) * t.format->bytes;
    const uint64_t all = uint64_t(t.pitch) * (l.height - 1) + row;
    if (l.width > 16384 || l.height > 16384 || all > (128u << 20)) return Problem::TooLarge;
    l.bytes = t.bytes = t.face_bytes = uint32_t(all);
    return Problem::None;
}

}  // namespace

Problem texture_layout(const KelvinState& s, unsigned stage, TextureLayout& t) {
    const uint32_t word = s.texture(stage, kTextureFormat);
    t = TextureLayout{};
    t.number = frag::texture_format(word);
    t.format = &color_format(t.number);
    t.shape = frag::texture_view(s, stage).shape;
    t.axes = std::clamp(word >> 4 & 15, 1u, 3u);
    if (t.format->layout == Layout::Unknown) return Problem::UnknownFormat;
    if (t.format->layout == Layout::Linear) return rows(s, stage, t);

    if (t.shape == frag::Shape::Cube) t.axes = 2;
    t.border = !(word & 8);
    const std::array<uint32_t, 3> size = {1u << (word >> 20 & 15), t.axes > 1 ? 1u << (word >> 24 & 15) : 1u, t.axes > 2 ? 1u << (word >> 28 & 15) : 1u};
    if (t.shape == frag::Shape::Cube && size[0] != size[1]) return Problem::CubeNotSquare;
    const uint32_t chain = uint32_t(std::bit_width(std::max({size[0], size[1], size[2]})));
    t.levels = std::min({std::max(word >> 16 & 15, 1u), chain, reachable_levels(s.texture(stage, kTextureControl0)), kMostLevels});
    t.faces = t.shape == frag::Shape::Cube ? 6 : 1;
    uint64_t at = 0;
    for (uint32_t n = 0; n < t.levels; ++n) {
        Level& l = t.level[n];
        l.width = stored(size[0], n, t.border);
        l.height = stored(size[1], n, t.border && t.axes > 1);
        l.depth = stored(size[2], n, t.border && t.axes > 2);
        const uint64_t bytes = level_bytes(*t.format, l);
        if (at + bytes > (128u << 20)) return Problem::TooLarge;    // the chip's addresses end there
        l.at = uint32_t(at);
        l.bytes = uint32_t(bytes);
        at += bytes;
    }
    const uint32_t most = t.shape == frag::Shape::Volume ? 2048 : 16384;
    const Level& first = t.level[0];
    const uint64_t step = (at + kFaceStep - 1) / kFaceStep * kFaceStep, all = step * (t.faces - 1) + at;
    if (first.width > most || first.height > most || first.depth > most || all > (128u << 20)) return Problem::TooLarge;
    t.face_bytes = uint32_t(step);
    t.bytes = uint32_t(all);
    return Problem::None;
}

// Bits 0 and 1 of the format word say in which of the two memory objects the offset counts.
uint32_t texture_address(const KelvinState& s, unsigned stage) {
    const KelvinState::Dma& object = (s.texture(stage, kTextureFormat) & 3) == 2 ? s.texture_b : s.texture_a;
    return (object.base + s.texture(stage, kTextureOffset)) & 0x07FFFFFF;
}

Palette palette_of(const KelvinState& s, unsigned stage) {
    const uint32_t word = s.texture(stage, kTexturePalette);
    const KelvinState::Dma& object = word & 1 ? s.texture_b : s.texture_a;
    return {(object.base + (word & 0xFFFFFFC0)) & 0x07FFFFFF, 256u >> (word >> 2 & 3)};
}

}  // namespace nue::legacy::xbox::gfx::tex
