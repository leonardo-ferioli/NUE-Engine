// What text layers and objects share: a row of a tile as eight colour numbers, and mosaic across a line.
#pragma once
#include "nue_legacy/tile2d/line.hpp"

#include <cstdint>
#include <cstring>

namespace nue::legacy::tile2d {

// Eight colour numbers, the leftmost pixel in the lowest byte; 0 is a hole. `address` is that of the row, which never crosses a page: rows begin at multiples of their size.
inline uint64_t row_of_256(const View& memory, uint32_t address) {
    const uint8_t* page = memory.page(address);
    if (!page) return 0;
    uint64_t numbers;
    std::memcpy(&numbers, page + (address & 0x3FF8), 8);
    return numbers;
}
// Four bits a pixel, the left one in the lower half of its byte.
inline uint64_t row_of_16(const View& memory, uint32_t address) {
    const uint8_t* page = memory.page(address);
    if (!page) return 0;
    uint32_t halves;
    std::memcpy(&halves, page + (address & 0x3FFC), 4);
    uint64_t numbers = halves;
    numbers = (numbers | numbers << 16) & 0x0000FFFF0000FFFFull;
    numbers = (numbers | numbers << 8) & 0x00FF00FF00FF00FFull;
    return (numbers | numbers << 4) & 0x0F0F0F0F0F0F0F0Full;
}
inline uint64_t turned(uint64_t numbers) { return __builtin_bswap64(numbers); }

// The colour of a number, or a hole. Without a branch: which pixels are holes follows no pattern that a processor could guess.
inline uint16_t colored(const uint16_t* colors, uint32_t number) { return uint16_t((colors[number] | kOpaque) & (0u - uint32_t(number != 0))); }

// How far the line lies below the first one of its mosaic block.
inline uint32_t rows_down(const Mosaic& mosaic, uint32_t y) { return mosaic.row >= 0 ? uint32_t(mosaic.row) : mosaic.height > 1 ? y % mosaic.height : 0; }

// Every pixel takes the colour of its block's first one; blocks begin at the edge of the screen and not at that of the layer.
inline void spread(Line& line, uint32_t block, uint32_t width) {
    if (block <= 1) return;
    for (uint32_t first = 0; first < width; first += block)
        for (uint32_t x = first + 1; x < first + block && x < width; ++x) line[x] = line[first];
}

}  // namespace nue::legacy::tile2d
