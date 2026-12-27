// Morton order: known positions, and there and back for every size.
#include "nue_test.h"
#include "texture/swizzle.hpp"

#include <vector>

using namespace nue::legacy::xbox::gfx;

TEST_CASE(positions) {
    const SwizzleMasks square = swizzle_masks(8, 8), wide = swizzle_masks(16, 2), box = swizzle_masks(4, 4, 4);
    CHECK(square.x == 0x15 && square.y == 0x2A && square.z == 0);
    CHECK(wide.x == 0x1D && wide.y == 0x02);                                        // x0 y0 x1 x2 x3
    CHECK(box.x == 0x09 && box.y == 0x12 && box.z == 0x24);
    CHECK_EQ(swizzled_index(square, 3, 5), 0x05u | 0x22u);
    CHECK_EQ(swizzled_index(wide, 9, 1), 0x11u | 0x02u);
    CHECK_EQ(swizzled_index(box, 3, 0, 3), 0x09u | 0x24u);
    CHECK(swizzle_masks(1, 1).x == 0);
}
TEST_CASE(there_and_back) {
    for (const uint32_t bytes : {1u, 2u, 4u, 8u}) for (const uint32_t width : {1u, 2u, 8u, 32u}) for (const uint32_t height : {1u, 4u, 16u}) for (const uint32_t depth : {1u, 2u, 8u}) {
        const SwizzleSize size{width, height, depth, bytes};
        const uint32_t row = width * bytes + 5, slice = row * height + 3, all = width * height * depth * bytes;
        std::vector<uint8_t> swizzled(all), rows(size_t(slice) * depth, 0xEE), again(all);
        for (uint32_t n = 0; n < all; ++n) swizzled[n] = uint8_t(n * 7 + n / 256);
        unswizzle(size, swizzled.data(), rows.data(), row, slice);
        const SwizzleMasks m = swizzle_masks(width, height, depth);
        unsigned wrong = 0;
        for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x)
            wrong += std::memcmp(&rows[size_t(z) * slice + y * row + x * bytes], &swizzled[size_t(swizzled_index(m, x, y, z)) * bytes], bytes) != 0;
        CHECK_EQ(wrong, 0u);
        CHECK(rows[width * bytes] == 0xEE);                                         // between the rows nothing is written
        swizzle(size, rows.data(), row, slice, again.data());
        CHECK(again == swizzled);
    }
}

TEST_MAIN_BEGIN
    RUN(positions);
    RUN(there_and_back);
TEST_MAIN_END
