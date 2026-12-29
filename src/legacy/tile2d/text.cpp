// Layers of tiles that scroll.
#include "nue_legacy/tile2d/line.hpp"
#include "tiles.hpp"

#include <algorithm>

namespace nue::legacy::tile2d {

// A map is one, two or four blocks of 32 x 32 entries (2 KiB each), side by side first and then below. An entry: bits 0 to 9 the tile, 10 and 11 mirrored across and down,
// 12 to 15 the palette: one of 16 with 16 colours, or with 256 colours one of the 16 extended ones.
void draw_text(const TextLayer& layer, const View& memory, const Palette& palette, Mosaic mosaic, uint32_t y, uint32_t width, Line& out) {
    width = std::min(width, kMaxWidth);
    const uint32_t down = (y - (layer.mosaic ? rows_down(mosaic, y) : 0) + layer.y) & (layer.height - 1);
    const uint32_t across = layer.x & (layer.width - 1), skipped = across & 7;
    const uint32_t map_row = layer.map + (down >> 8) * (layer.width >> 8) * 0x800 + (down >> 3 & 31) * 64;
    const uint32_t tile_bytes = layer.colors256 ? 64 : 32;

    // Whole tiles, and then the piece of them that the screen shows.
    std::array<uint16_t, kMaxWidth + 16> tiles;
    uint16_t* to = tiles.data();
    for (uint32_t column = across >> 3, left = (skipped + width + 7) >> 3; left; --left, ++column, to += 8) {
        const uint32_t block = column >> 5 & ((layer.width >> 8) - 1);
        const uint32_t entry = memory.half(map_row + block * 0x800 + (column & 31) * 2);
        const uint32_t row = entry & 0x800 ? 7 - (down & 7) : down & 7;
        const uint32_t address = layer.tiles + (entry & 0x3FF) * tile_bytes + row * (tile_bytes >> 3);
        uint64_t numbers = layer.colors256 ? row_of_256(memory, address) : row_of_16(memory, address);
        if (!numbers) {
            std::fill_n(to, 8, uint16_t(0));
            continue;
        }
        if (entry & 0x400) numbers = turned(numbers);
        const uint16_t* colors = !layer.colors256 ? palette.standard + (entry >> 12) * 16 : palette.extended ? palette.extended + (entry >> 12) * 256 : palette.standard;
        for (uint32_t i = 0; i < 8; ++i, numbers >>= 8) {
            const uint32_t number = numbers & 0xFF;
            to[i] = number ? uint16_t(colors[number] | kOpaque) : uint16_t(0);
        }
    }
    std::copy_n(tiles.data() + skipped, width, out.data());
    std::fill(out.begin() + width, out.end(), uint16_t(0));
    if (layer.mosaic) spread(out, mosaic.width, width);
}

}  // namespace nue::legacy::tile2d
