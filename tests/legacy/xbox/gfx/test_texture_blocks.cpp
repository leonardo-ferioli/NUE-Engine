// Compressed textures: blocks decoded by hand, and the order of the blocks of a volume.
#include "nue_test.h"
#include "texture/blocks.hpp"

#include <vector>

using namespace nue::legacy::xbox::gfx::tex;

namespace {
// Two colours of 565, and the same number for the four texels of each row: row n has number n.
std::vector<uint8_t> colors(uint32_t first, uint32_t second) { return {uint8_t(first), uint8_t(first >> 8), uint8_t(second), uint8_t(second >> 8), 0x00, 0x55, 0xAA, 0xFF}; }
bool rows_are(const uint32_t* t, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    const uint32_t rows[4] = {a, b, c, d};
    for (uint32_t n = 0; n < 16; ++n) if (t[n] != rows[n / 4]) { std::printf("  texel %u: %08X\n", unsigned(n), unsigned(t[n])); return false; }
    return true;
}
}  // namespace

TEST_CASE(bc1) {
    uint32_t t[16];
    decode_block(Bits::Bc1, colors(0xFFFF, 0x0000).data(), t);
    CHECK(rows_are(t, 0xFFFFFFFF, 0xFF000000, 0xFFAAAAAA, 0xFF555555));
    decode_block(Bits::Bc1, colors(0x0000, 0xFFFF).data(), t);                      // not above: one colour between, and a hole
    CHECK(rows_are(t, 0xFF000000, 0xFFFFFFFF, 0xFF808080, 0x00000000));
    decode_block(Bits::Bc1, colors(0xF800, 0x07E0).data(), t);
    CHECK(rows_are(t, 0xFFFF0000, 0xFF00FF00, 0xFFAA5500, 0xFF55AA00));
    decode_block(Bits::Bc1, colors(0x8410, 0x0821).data(), t);
    CHECK(t[0] == 0xFF848284 && t[4] == 0xFF080408);
}
TEST_CASE(numbers_within_a_row) {                                                   // the lowest two bits are the first texel
    uint32_t t[16];
    const std::vector<uint8_t> block = {0xFF, 0xFF, 0x00, 0x00, 0xE4, 0x1B, 0xE4, 0x1B};
    decode_block(Bits::Bc1, block.data(), t);
    CHECK(t[0] == 0xFFFFFFFF && t[1] == 0xFF000000 && t[2] == 0xFFAAAAAA && t[3] == 0xFF555555);
    CHECK(t[4] == 0xFF555555 && t[5] == 0xFFAAAAAA && t[6] == 0xFF000000 && t[7] == 0xFFFFFFFF);
}
TEST_CASE(bc2) {
    std::vector<uint8_t> block = {0x10, 0x32, 0x54, 0x76, 0x98, 0xBA, 0xDC, 0xFE};
    const std::vector<uint8_t> c = colors(0x0000, 0xFFFF);                          // here two colours between, whichever is above
    block.insert(block.end(), c.begin(), c.end());
    uint32_t t[16];
    decode_block(Bits::Bc2, block.data(), t);
    bool ok = true;
    const uint32_t rgb[4] = {0x000000, 0xFFFFFF, 0x555555, 0xAAAAAA};
    for (uint32_t n = 0; n < 16; ++n) ok &= t[n] == (n * 17 << 24 | rgb[n / 4]);
    CHECK(ok);
}
TEST_CASE(bc3) {
    const auto alphas = [](uint8_t a, uint8_t b) {
        std::vector<uint8_t> block = {a, b};
        uint64_t numbers = 0;
        for (uint64_t n = 0; n < 16; ++n) numbers |= (n & 7) << (3 * n);
        for (uint32_t n = 0; n < 6; ++n) block.push_back(uint8_t(numbers >> (8 * n)));
        const std::vector<uint8_t> c = colors(0xFFFF, 0xFFFF);
        block.insert(block.end(), c.begin(), c.end());
        uint32_t t[16];
        decode_block(Bits::Bc3, block.data(), t);
        std::vector<uint32_t> out;
        for (uint32_t n = 0; n < 16; ++n) { CHECK((t[n] & 0xFFFFFF) == 0xFFFFFF); out.push_back(t[n] >> 24); }
        return out;
    };
    const std::vector<uint32_t> eight = alphas(255, 0), six = alphas(0, 255);
    const std::vector<uint32_t> expect_eight = {255, 0, 219, 182, 146, 109, 73, 36}, expect_six = {0, 255, 51, 102, 153, 204, 0, 255};
    for (uint32_t n = 0; n < 16; ++n) { CHECK_EQ(eight[n], expect_eight[n & 7]); CHECK_EQ(six[n], expect_six[n & 7]); }
}

// Up to four slices together: block after block goes through them. What is left over at the end stands together too.
TEST_CASE(volumes) {
    const BlockSize four{8, 8, 4}, six{8, 4, 6}, two{4, 8, 2};
    CHECK_EQ(block_index(four, 0, 0, 0), 0u);
    CHECK_EQ(block_index(four, 0, 0, 3), 3u);
    CHECK_EQ(block_index(four, 1, 0, 0), 4u);
    CHECK_EQ(block_index(four, 0, 1, 0), 8u);
    CHECK_EQ(block_index(four, 1, 1, 2), 14u);
    CHECK_EQ(block_index(six, 1, 0, 3), 7u);
    CHECK_EQ(block_index(six, 0, 0, 4), 8u);
    CHECK_EQ(block_index(six, 1, 0, 5), 11u);
    CHECK_EQ(block_index(two, 0, 1, 1), 3u);

    // Every block once, whatever the size is, and the ordered volume is the slices one after the other.
    for (const uint32_t depth : {1u, 2u, 4u, 8u, 16u}) for (const uint32_t width : {1u, 4u, 16u}) {
        const BlockSize size{width, 8, depth};
        const uint32_t wide = blocks_of(width), count = wide * 2 * depth;
        std::vector<uint8_t> from(size_t(count) * 8), to(from.size());
        for (uint32_t n = 0; n < count; ++n) std::memcpy(&from[size_t(n) * 8], &n, 4);
        order_blocks(size, 8, from.data(), to.data());
        std::vector<bool> seen(count);
        bool ok = true;
        for (uint32_t z = 0, n = 0; z < depth; ++z) for (uint32_t y = 0; y < 2; ++y) for (uint32_t x = 0; x < wide; ++x, ++n) {
            uint32_t was = 0;
            std::memcpy(&was, &to[size_t(n) * 8], 4);
            ok &= was < count && !seen[was] && was == block_index(size, x, y, z);
            if (was < count) seen[was] = true;
        }
        CHECK(ok);
    }
}
TEST_CASE(a_volume_as_colors) {
    const BlockSize size{8, 4, 4};
    std::vector<uint8_t> from;
    for (uint32_t n = 0; n < 8; ++n) { const std::vector<uint8_t> c = colors(n * 0x0841, 0); from.insert(from.end(), c.begin(), c.end()); }     // block n: a grey of its own
    std::vector<uint32_t> to(8 * 4 * 4);
    decode_blocks(size, Bits::Bc1, from.data(), reinterpret_cast<uint8_t*>(to.data()));
    for (uint32_t z = 0; z < 4; ++z) for (uint32_t x = 0; x < 8; x += 4) CHECK_EQ(to[size_t(z) * 32 + x] >> 3 & 31, z + 4 * (x / 4));
    // A picture smaller than its block takes the corner of it.
    uint32_t corner[2] = {0, 0xEEEEEEEE};
    decode_blocks({1, 1, 1}, Bits::Bc1, colors(0xFFFF, 0).data(), reinterpret_cast<uint8_t*>(corner));
    CHECK(corner[0] == 0xFFFFFFFF && corner[1] == 0xEEEEEEEE);
}

TEST_MAIN_BEGIN
    RUN(bc1);
    RUN(numbers_within_a_row);
    RUN(bc2);
    RUN(bc3);
    RUN(volumes);
    RUN(a_volume_as_colors);
TEST_MAIN_END
