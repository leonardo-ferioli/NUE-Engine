// The order of texels in tiled memory.
//
// Micro tile: 8 x 8 elements, in Morton order (display modes have another one). 1D modes put micro tiles in rows. 2D modes spread them over 8 pipes and 4 banks:
// of an offset inside one bank, the low 8 bits stay at the bottom of the address, then come 3 bits of pipe and 2 of bank, then the rest.
#pragma once
#include "nue_legacy/d3d11x/tiling.hpp"

namespace nue::d3d11x::tiling {

inline constexpr uint32_t kPipes = 8, kBanks = 4;

struct Macro { uint32_t bank_height, width, height; };   // micro tiles stacked in a bank; size of a macro tile in elements
constexpr Macro macro(uint32_t element_bytes) {
    return element_bytes == 1 ? Macro{4, 128, 64} : element_bytes == 2 ? Macro{2, 64, 64} : Macro{1, 64, 32};
}
constexpr uint32_t bit(uint32_t v, uint32_t i) { return v >> i & 1; }

constexpr bool is_linear(uint32_t m) { return m == LinearAligned || m == LinearGeneral; }
constexpr bool is_1d(uint32_t m) { return m == Thin1D || m == Display1D || m == Depth1D; }
constexpr bool is_2d(uint32_t m) { return m == Thin2D || m == Display2D || m <= Depth2D4 || m == Depth2D6 || m == Depth2D7; }
constexpr bool is_display(uint32_t m) { return m == Display1D || m == Display2D; }
constexpr uint32_t to_1d(uint32_t m) { return m == Display2D ? uint32_t(Display1D) : m == Thin2D ? uint32_t(Thin1D) : uint32_t(Depth1D); }

// Position of (x, y) in its micro tile.
constexpr uint32_t micro_index(uint32_t x, uint32_t y, uint32_t element_bytes, bool display) {
    const auto pack = [](uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f) { return a | b << 1 | c << 2 | d << 3 | e << 4 | f << 5; };
    const uint32_t x0 = bit(x, 0), x1 = bit(x, 1), x2 = bit(x, 2), y0 = bit(y, 0), y1 = bit(y, 1), y2 = bit(y, 2);
    if (!display) return pack(x0, y0, x1, y1, x2, y2);
    switch (element_bytes) {
        case 1: return pack(x0, x1, x2, y1, y0, y2);
        case 2: return pack(x0, x1, x2, y0, y1, y2);
        case 4: return pack(x0, x1, y0, x2, y1, y2);
        case 8: return pack(x0, y0, x1, x2, y1, y2);
        default: return pack(y0, x0, x1, x2, y1, y2);
    }
}

// The start of a micro tile of a 2D level: `linear` counts bytes inside its bank, `channel` is bank and pipe, already in place.
struct TileStart { uint64_t linear; uint32_t channel; };
inline TileStart tile_start(uint32_t x, uint32_t y, uint32_t slice, uint32_t pitch, uint32_t element_bytes) {
    const Macro m = macro(element_bytes);
    const uint64_t in_bank = uint64_t(m.width) * m.height * element_bytes / (kPipes * kBanks);
    const uint32_t row = y >> 3, ty = row / m.bank_height, tx = x >> 6;
    const uint32_t pipe = (bit(x, 3) ^ bit(y, 3) ^ bit(x, 4)) | (bit(x, 4) ^ bit(y, 4)) << 1 | (bit(x, 5) ^ bit(ty, 2)) << 2;
    const uint32_t bank = ((bit(tx, 0) ^ bit(ty, 1) ^ bit(ty, 2)) | (bit(tx, 1) ^ bit(ty, 0)) << 1) ^ (slice & (kBanks - 1));   // slices start in different banks
    return {(uint64_t(y / m.height) * (pitch / m.width) + x / m.width) * in_bank + uint64_t(row % m.bank_height) * 64 * element_bytes, pipe << 8 | bank << 11};
}
constexpr uint64_t spread(uint64_t linear, uint32_t channel) { return linear >> 8 << 13 | channel | (linear & 255); }

}  // namespace nue::d3d11x::tiling
