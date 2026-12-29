#include "texture/swizzle.hpp"

#include <cstring>

namespace nue::legacy::xbox::gfx {
namespace {
// Counts in the bits of `mask` and leaves the others alone.
uint32_t next(uint32_t at, uint32_t mask) { return (at - mask) & mask; }

uint32_t spread(uint32_t value, uint32_t mask) {
    uint32_t out = 0;
    for (; mask; mask &= mask - 1, value >>= 1) if (value & 1) out |= mask & (0u - mask);
    return out;
}

template <uint32_t Bytes, bool Back> void move(uint8_t* swizzled, uint8_t* rows) {
    if constexpr (Back) std::memcpy(swizzled, rows, Bytes);
    else std::memcpy(rows, swizzled, Bytes);
}

struct Sides { uint8_t* swizzled; uint8_t* rows; uint32_t row_pitch, slice_pitch; };

// Any size. The lowest bit is x's, so two neighbours of a row are neighbours in memory and move together.
template <uint32_t Bytes, bool Back> void by_pairs(const SwizzleSize& s, const SwizzleMasks& m, const Sides& to) {
    const uint32_t mask_x = m.x & ~1u;
    for (uint32_t z = 0, at_z = 0; z < s.depth; ++z, at_z = next(at_z, m.z)) {
        for (uint32_t y = 0, at_y = 0; y < s.height; ++y, at_y = next(at_y, m.y)) {
            uint8_t* const row = to.rows + size_t(z) * to.slice_pitch + size_t(y) * to.row_pitch;
            if (s.width == 1) { move<Bytes, Back>(to.swizzled + size_t(at_y | at_z) * Bytes, row); continue; }
            for (uint32_t x = 0, at_x = 0; x < s.width; x += 2, at_x = next(at_x, mask_x))
                move<2 * Bytes, Back>(to.swizzled + size_t(at_x | at_y | at_z) * Bytes, row + size_t(x) * Bytes);
        }
    }
}

// Flat pictures of at least four pixels both ways: the four lowest bits are x, y, x, y, so sixteen pixels that follow each other are a square of 4 x 4.
template <uint32_t Bytes, bool Back> void by_squares(const SwizzleSize& s, const SwizzleMasks& m, const Sides& to) {
    static constexpr uint32_t kLine[4] = {0, 2, 8, 10};
    const uint32_t mask_x = m.x & ~15u, mask_y = m.y & ~15u;
    for (uint32_t y = 0, at_y = 0; y < s.height; y += 4, at_y = next(at_y, mask_y)) {
        uint8_t* const rows = to.rows + size_t(y) * to.row_pitch;
        for (uint32_t x = 0, at_x = 0; x < s.width; x += 4, at_x = next(at_x, mask_x)) {
            uint8_t* const square = to.swizzled + size_t(at_x | at_y) * Bytes;
            for (uint32_t line = 0; line < 4; ++line) {
                uint8_t* const row = rows + size_t(line) * to.row_pitch + size_t(x) * Bytes;
                move<2 * Bytes, Back>(square + kLine[line] * Bytes, row);
                move<2 * Bytes, Back>(square + (kLine[line] + 4) * Bytes, row + 2 * Bytes);
            }
        }
    }
}

template <uint32_t Bytes, bool Back> void walk(const SwizzleSize& s, uint8_t* swizzled, uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch) {
    const SwizzleMasks m = swizzle_masks(s.width, s.height, s.depth);
    const Sides to{swizzled, rows, row_pitch, slice_pitch};
    if (s.depth == 1 && s.width >= 4 && s.height >= 4) by_squares<Bytes, Back>(s, m, to);
    else by_pairs<Bytes, Back>(s, m, to);
}
template <bool Back> void walk(const SwizzleSize& s, uint8_t* swizzled, uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch) {
    switch (s.bytes_per_pixel) {
        case 1: return walk<1, Back>(s, swizzled, rows, row_pitch, slice_pitch);
        case 2: return walk<2, Back>(s, swizzled, rows, row_pitch, slice_pitch);
        case 4: return walk<4, Back>(s, swizzled, rows, row_pitch, slice_pitch);
        case 8: return walk<8, Back>(s, swizzled, rows, row_pitch, slice_pitch);
        default: return;
    }
}
}  // namespace

SwizzleMasks swizzle_masks(uint32_t width, uint32_t height, uint32_t depth) {
    SwizzleMasks m;
    uint32_t bit = 1;
    for (uint32_t size = 1; size && (size < width || size < height || size < depth); size <<= 1) {
        if (size < width) { m.x |= bit; bit <<= 1; }
        if (size < height) { m.y |= bit; bit <<= 1; }
        if (size < depth) { m.z |= bit; bit <<= 1; }
    }
    return m;
}
uint32_t swizzled_index(const SwizzleMasks& m, uint32_t x, uint32_t y, uint32_t z) { return spread(x, m.x) | spread(y, m.y) | spread(z, m.z); }

void unswizzle(const SwizzleSize& s, const uint8_t* swizzled, uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch) {
    walk<false>(s, const_cast<uint8_t*>(swizzled), rows, row_pitch, slice_pitch);
}
void swizzle(const SwizzleSize& s, const uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch, uint8_t* swizzled) {
    walk<true>(s, swizzled, const_cast<uint8_t*>(rows), row_pitch, slice_pitch);
}

}  // namespace nue::legacy::xbox::gfx
