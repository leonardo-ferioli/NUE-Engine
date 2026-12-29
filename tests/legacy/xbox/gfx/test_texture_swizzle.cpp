// Morton order: known positions, every size against a version that takes the bits one by one, there and back, and how long the usual sizes take.
#include "nue_test.h"
#include "texture/swizzle.hpp"

#include <algorithm>
#include <chrono>
#include <vector>

using namespace nue::legacy::xbox::gfx;

namespace {

// The order as the description has it: the lowest bit of x, that of y, that of z, the next of x... and whoever has no more bits is left out.
uint32_t bit_by_bit(uint32_t width, uint32_t height, uint32_t depth, uint32_t x, uint32_t y, uint32_t z) {
    uint32_t index = 0, place = 0;
    for (uint32_t bit = 0; bit < 16; ++bit) {
        if (width >> bit > 1) index |= (x >> bit & 1) << place++;
        if (height >> bit > 1) index |= (y >> bit & 1) << place++;
        if (depth >> bit > 1) index |= (z >> bit & 1) << place++;
    }
    return index;
}

// One pixel after the other, with the masks: what the module's own version is measured against.
template <class T> void one_by_one(const SwizzleMasks& m, uint32_t width, uint32_t height, const T* swizzled, T* rows) {
    for (uint32_t y = 0, at_y = 0; y < height; ++y, at_y = (at_y - m.y) & m.y)
        for (uint32_t x = 0, at_x = 0; x < width; ++x, at_x = (at_x - m.x) & m.x) rows[size_t(y) * width + x] = swizzled[at_x | at_y];
}

// How many times faster the module's version is.
template <class T> double measure(uint32_t side) {
    const uint32_t pixels = side * side, bytes = uint32_t(sizeof(T));
    std::vector<T> swizzled(pixels), rows(pixels), plain(pixels), again(pixels);
    for (uint32_t n = 0; n < pixels; ++n) swizzled[n] = T(n * 2654435761u >> 7);
    const SwizzleMasks masks = swizzle_masks(side, side);
    const uint32_t rounds = std::max(1u, (1u << 22) / pixels);
    const auto time = [&](auto&& f) {                               // the best of five, in nanoseconds for each pixel
        double best = 1e9;
        for (int n = 0; n < 5; ++n) {
            const auto start = std::chrono::steady_clock::now();
            for (uint32_t round = 0; round < rounds; ++round) f();
            best = std::min(best, std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count() / rounds / pixels);
        }
        return best;
    };
    const SwizzleSize size{side, side, 1, bytes};
    const double slow = time([&] { one_by_one(masks, side, side, swizzled.data(), plain.data()); });
    const double fast = time([&] { unswizzle(size, reinterpret_cast<const uint8_t*>(swizzled.data()), reinterpret_cast<uint8_t*>(rows.data()), side * bytes, 0); });
    const double back = time([&] { swizzle(size, reinterpret_cast<const uint8_t*>(rows.data()), side * bytes, 0, reinterpret_cast<uint8_t*>(again.data())); });
    CHECK(rows == plain && again == swizzled);
    std::printf("  %4u x %-4u of %u bytes: %.3f ns a pixel, back %.3f; one by one %.3f\n", unsigned(side), unsigned(side), unsigned(bytes), fast, back, slow);
    return slow / fast;
}

}  // namespace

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
TEST_CASE(every_size) {
    for (const uint32_t bytes : {1u, 2u, 4u, 8u}) for (const uint32_t width : {1u, 2u, 4u, 8u, 32u, 128u}) for (const uint32_t height : {1u, 2u, 4u, 16u, 64u}) for (const uint32_t depth : {1u, 2u, 8u}) {
        const SwizzleSize size{width, height, depth, bytes};
        const uint32_t row = width * bytes + 5, slice = row * height + 3, all = width * height * depth * bytes;
        std::vector<uint8_t> swizzled(all), rows(size_t(slice) * depth, 0xEE), again(all);
        for (uint32_t n = 0; n < all; ++n) swizzled[n] = uint8_t(n * 7 + n / 256);
        unswizzle(size, swizzled.data(), rows.data(), row, slice);
        const SwizzleMasks m = swizzle_masks(width, height, depth);
        unsigned wrong = 0;
        for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < height; ++y) for (uint32_t x = 0; x < width; ++x) {
            const uint32_t index = bit_by_bit(width, height, depth, x, y, z);
            wrong += swizzled_index(m, x, y, z) != index;
            wrong += std::memcmp(&rows[size_t(z) * slice + size_t(y) * row + size_t(x) * bytes], &swizzled[size_t(index) * bytes], bytes) != 0;
        }
        CHECK_EQ(wrong, 0u);
        bool gaps = true;                                                           // between the rows nothing is written
        for (uint32_t z = 0; z < depth; ++z) for (uint32_t y = 0; y < height; ++y) for (uint32_t n = 0; n < 5; ++n) gaps &= rows[size_t(z) * slice + size_t(y) * row + size_t(width) * bytes + n] == 0xEE;
        CHECK(gaps);
        swizzle(size, rows.data(), row, slice, again.data());
        CHECK(again == swizzled);
    }
}
// The squares are only worth their lines if they are faster than the plain loop. They were at least one and a half times as fast on every machine of the CI; the bound is
// lower than that, because other tests run at the same time.
TEST_CASE(speed) {
    for (const uint32_t side : {64u, 256u, 1024u}) CHECK(measure<uint8_t>(side) > 1 && measure<uint16_t>(side) > 1 && measure<uint32_t>(side) > 1);
}

TEST_MAIN_BEGIN
    RUN(positions);
    RUN(every_size);
    RUN(speed);
TEST_MAIN_END
