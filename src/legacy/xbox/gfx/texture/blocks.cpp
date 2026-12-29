#include "texture/blocks.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::gfx::tex {
namespace {

struct Color { uint32_t r, g, b; };
Color color_of(uint32_t v) { return {(v >> 11 & 31) << 3 | (v >> 13 & 7), (v >> 5 & 63) << 2 | (v >> 9 & 3), (v & 31) << 3 | (v >> 2 & 7)}; }
uint32_t mix(const Color& a, const Color& b, uint32_t of_a, uint32_t of_b) {
    const uint32_t all = of_a + of_b;
    const auto part = [&](uint32_t x, uint32_t y) { return (x * of_a + y * of_b + all / 2) / all; };
    return part(a.r, b.r) << 16 | part(a.g, b.g) << 8 | part(a.b, b.b);
}

uint32_t word(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, 4);
    return v;
}

// Eight bytes: two colours of 565 and sixteen numbers of two bits. With the first colour not above the second, DXT1 has only one colour between them, and black without
// alpha; the other formats always have two between.
void colors(const uint8_t* block, bool with_hole, uint32_t* texels) {
    const uint32_t ends = word(block), first = ends & 0xFFFF, second = ends >> 16;
    const Color a = color_of(first), b = color_of(second);
    uint32_t table[4] = {0xFF000000 | mix(a, b, 1, 0), 0xFF000000 | mix(a, b, 0, 1), 0, 0};
    if (with_hole && first <= second) table[2] = 0xFF000000 | mix(a, b, 1, 1);
    else { table[2] = 0xFF000000 | mix(a, b, 2, 1); table[3] = 0xFF000000 | mix(a, b, 1, 2); }
    const uint32_t numbers = word(block + 4);
    for (uint32_t n = 0; n < 16; ++n) texels[n] = table[numbers >> (2 * n) & 3];
}

void set_alpha(uint32_t& texel, uint32_t alpha) { texel = (texel & 0xFFFFFF) | alpha << 24; }

// Four bits for each texel.
void alphas_of_bc2(const uint8_t* block, uint32_t* texels) {
    for (uint32_t n = 0; n < 16; ++n) set_alpha(texels[n], (block[n / 2] >> (4 * (n & 1)) & 15) * 17u);
}
// Two alphas and sixteen numbers of three bits: six values between, or four and both ends of the range.
void alphas_of_bc3(const uint8_t* block, uint32_t* texels) {
    const uint32_t a = block[0], b = block[1];
    uint32_t table[8] = {a, b, 0, 0, 0, 0, 0, 255};
    const uint32_t steps = a > b ? 7 : 5;
    for (uint32_t n = 1; n < steps; ++n) table[n + 1] = ((steps - n) * a + n * b + steps / 2) / steps;
    uint64_t numbers = 0;
    for (uint32_t n = 0; n < 6; ++n) numbers |= uint64_t(block[2 + n]) << (8 * n);
    for (uint32_t n = 0; n < 16; ++n) set_alpha(texels[n], table[numbers >> (3 * n) & 7]);
}

}  // namespace

size_t block_index(const BlockSize& size, uint32_t across, uint32_t down, uint32_t slice) {
    const size_t wide = blocks_of(size.width), high = blocks_of(size.height), group = slice / 4 * 4, together = std::min<size_t>(size.depth - group, 4);
    return group * wide * high + (down * wide + across) * together + slice % 4;
}

void order_blocks(const BlockSize& size, uint32_t bytes, const uint8_t* from, uint8_t* to) {
    const uint32_t wide = blocks_of(size.width), high = blocks_of(size.height);
    if (size.depth <= 1) { std::memcpy(to, from, size_t(wide) * high * bytes); return; }
    for (uint32_t z = 0; z < size.depth; ++z) for (uint32_t y = 0; y < high; ++y) for (uint32_t x = 0; x < wide; ++x, to += bytes)
        std::memcpy(to, from + block_index(size, x, y, z) * bytes, bytes);
}

void decode_block(Bits bits, const uint8_t* block, uint32_t* texels) {
    switch (bits) {
        case Bits::Bc1: colors(block, true, texels); return;
        case Bits::Bc2: colors(block + 8, false, texels); alphas_of_bc2(block, texels); return;
        case Bits::Bc3: colors(block + 8, false, texels); alphas_of_bc3(block, texels); return;
        default: std::fill_n(texels, 16, 0u); return;
    }
}

void decode_blocks(const BlockSize& size, Bits bits, const uint8_t* from, uint8_t* to) {
    const uint32_t bytes = bits == Bits::Bc1 ? 8 : 16;
    const size_t row = size_t(size.width) * 4;
    for (uint32_t z = 0; z < size.depth; ++z, to += row * size.height) {
        for (uint32_t y = 0; y < size.height; y += 4) for (uint32_t x = 0; x < size.width; x += 4) {
            uint32_t texels[16];
            decode_block(bits, from + block_index(size, x / 4, y / 4, z) * bytes, texels);
            const uint32_t across = std::min(size.width - x, 4u), down = std::min(size.height - y, 4u);
            for (uint32_t line = 0; line < down; ++line) std::memcpy(to + (y + line) * row + size_t(x) * 4, texels + 4 * line, size_t(across) * 4);
        }
    }
}

}  // namespace nue::legacy::xbox::gfx::tex
