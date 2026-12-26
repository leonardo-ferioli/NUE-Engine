// Elements between tiled and linear memory. Samples of a multisampled texture are kept one after the other for each element; only the offset function knows them.
#include "tiling/address.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x::tiling {

uint64_t element_offset(const Layout& layout, uint32_t plane, uint32_t level, uint32_t x, uint32_t y, uint32_t slice, uint32_t sample) {
    if (plane >= layout.plane_count || level >= layout.levels) return 0;
    const Plane& p = layout.planes[plane];
    const Level& l = p.levels[level];
    const uint32_t e = p.element_bytes;
    const uint64_t start = p.offset + l.offset + l.slice_bytes * slice;
    if (is_linear(l.mode)) return start + (uint64_t(y) * l.pitch + x) * e * layout.samples + uint64_t(sample) * e;
    const uint64_t in_tile = (uint64_t(sample) * 64 + micro_index(x, y, e, is_display(l.mode))) * e;
    if (is_1d(l.mode)) return start + (uint64_t(y >> 3) * (l.pitch >> 3) + (x >> 3)) * 64 * e * layout.samples + in_tile;
    TileStart t = tile_start(x, y, slice, l.pitch, e);
    t.linear = t.linear * layout.samples + in_tile;
    return start + spread(t.linear, t.channel);
}

// `E`: bytes of an element. Calls move(tiled address, row address) for each one.
template <uint32_t E, class Tiled, class Rows, class Move> static void walk(const Level& l, uint32_t slice, Tiled* tiled, Rows* rows, uint32_t row_pitch, Move&& move) {
    if (is_linear(l.mode)) {
        for (uint32_t y = 0; y < l.height; ++y) for (uint32_t x = 0; x < l.width; ++x) move(tiled + (size_t(y) * l.pitch + x) * E, rows + size_t(y) * row_pitch + size_t(x) * E);
        return;
    }
    std::array<uint16_t, 64> order;
    const bool display = is_display(l.mode), flat = is_1d(l.mode);
    for (uint32_t i = 0; i < 64; ++i) order[i] = uint16_t(micro_index(i & 7, i >> 3, E, display) * E);
    for (uint32_t y = 0; y < l.height; y += 8) for (uint32_t x = 0; x < l.width; x += 8) {
        const TileStart t = flat ? TileStart{(uint64_t(y >> 3) * (l.pitch >> 3) + (x >> 3)) * 64 * E, 0} : tile_start(x, y, slice, l.pitch, E);
        const uint32_t w = std::min(8u, l.width - x), h = std::min(8u, l.height - y);
        for (uint32_t j = 0; j < h; ++j) for (uint32_t i = 0; i < w; ++i) {
            const uint64_t in_bank = t.linear + order[j * 8 + i];
            move(tiled + (flat ? in_bank : spread(in_bank, t.channel)), rows + size_t(y + j) * row_pitch + size_t(x + i) * E);
        }
    }
}
template <class Tiled, class Rows, class Move> static void walk(const Layout& layout, uint32_t plane, uint32_t level, uint32_t slice, Tiled* memory, Rows* rows, uint32_t row_pitch, Move&& move) {
    if (plane >= layout.plane_count || level >= layout.levels || layout.samples != 1) return;
    const Plane& p = layout.planes[plane];
    const Level& l = p.levels[level];
    Tiled* start = memory + p.offset + l.offset + l.slice_bytes * slice;
    switch (p.element_bytes) {
        case 1: return walk<1>(l, slice, start, rows, row_pitch, [&](Tiled* a, Rows* b) { move(a, b, std::integral_constant<size_t, 1>{}); });
        case 2: return walk<2>(l, slice, start, rows, row_pitch, [&](Tiled* a, Rows* b) { move(a, b, std::integral_constant<size_t, 2>{}); });
        case 4: return walk<4>(l, slice, start, rows, row_pitch, [&](Tiled* a, Rows* b) { move(a, b, std::integral_constant<size_t, 4>{}); });
        case 8: return walk<8>(l, slice, start, rows, row_pitch, [&](Tiled* a, Rows* b) { move(a, b, std::integral_constant<size_t, 8>{}); });
        case 16: return walk<16>(l, slice, start, rows, row_pitch, [&](Tiled* a, Rows* b) { move(a, b, std::integral_constant<size_t, 16>{}); });
        default: return;
    }
}

void read_slice(const Layout& l, uint32_t plane, uint32_t level, uint32_t slice, const std::byte* memory, std::byte* rows, uint32_t row_pitch) {
    walk(l, plane, level, slice, memory, rows, row_pitch, [](const std::byte* from, std::byte* to, auto n) { std::memcpy(to, from, n); });
}
void write_slice(const Layout& l, uint32_t plane, uint32_t level, uint32_t slice, std::byte* memory, const std::byte* rows, uint32_t row_pitch) {
    walk(l, plane, level, slice, memory, rows, row_pitch, [](std::byte* to, const std::byte* from, auto n) { std::memcpy(to, from, n); });
}

}  // namespace nue::d3d11x::tiling
