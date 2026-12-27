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

template <uint32_t Bytes, bool Back> void walk(const SwizzleSize& s, uint8_t* swizzled, uint8_t* rows, uint32_t row_pitch, uint32_t slice_pitch) {
    const SwizzleMasks m = swizzle_masks(s.width, s.height, s.depth);
    for (uint32_t z = 0, at_z = 0; z < s.depth; ++z, at_z = next(at_z, m.z)) {
        for (uint32_t y = 0, at_y = 0; y < s.height; ++y, at_y = next(at_y, m.y)) {
            uint8_t* row = rows + size_t(z) * slice_pitch + size_t(y) * row_pitch;
            for (uint32_t x = 0, at_x = 0; x < s.width; ++x, at_x = next(at_x, m.x)) {
                uint8_t* pixel = swizzled + size_t(at_x | at_y | at_z) * Bytes;
                if constexpr (Back) std::memcpy(pixel, row + size_t(x) * Bytes, Bytes);
                else std::memcpy(row + size_t(x) * Bytes, pixel, Bytes);
            }
        }
    }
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
