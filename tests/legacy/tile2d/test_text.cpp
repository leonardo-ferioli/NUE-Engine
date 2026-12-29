// Layers of tiles that scroll: the lines written out by hand.
#include "world.hpp"

using namespace world;

namespace {

constexpr uint32_t kMap = 0x4000;                                                   // the maps; the tiles lie at 0
// Its corners tell which way it lies.
constexpr const char* kTile = "12345678 1....... 2....... 3....... 4....... 5....... 6....... 9ABCDEF1";

std::string line(const TextLayer& layer, const Memory& memory, const Palette& colors, uint32_t y, Mosaic mosaic = {}, uint32_t count = 32) {
    Line out;
    out.fill(0xFFFF);
    draw_text(layer, memory.view(), colors, mosaic, y, 256, out);
    return text(out, 0, count);
}
#define CHECK_IS(got, expected) \
    do { const std::string got_ = got; CHECK_STR(got_.c_str(), expected); } while (0)

TEST_CASE(a_tile_lies_in_four_ways) {
    for (const bool colors256 : {false, true}) {
        Memory memory(2);
        Colors colors;
        memory.tile(colors256 ? 64 : 32, colors256, kTile);
        memory.half(kMap, 1);
        memory.half(kMap + 2, 1 | 0x400);
        memory.half(kMap + 4, 1 | 0x800);
        memory.half(kMap + 6, 1 | 0xC00);
        TextLayer layer;
        layer.map = kMap;
        layer.colors256 = colors256;
        CHECK_IS(line(layer, memory, colors.plain(), 0), "12345678876543219ABCDEF11FEDCBA9");
        CHECK_IS(line(layer, memory, colors.plain(), 1), "1..............16..............6");
        CHECK_IS(line(layer, memory, colors.plain(), 7), "9ABCDEF11FEDCBA91234567887654321");
        CHECK_IS(line(layer, memory, colors.plain(), 8), "................................");
    }
}

TEST_CASE(where_the_colours_come_from) {
    Memory memory(2);
    Colors colors;
    memory.tile(32, false, "12345678");
    memory.fill(64 * 3, 64, 0xC5);                                                  // a tile of 256 colours, all of number 0xC5
    memory.half(kMap, 1 | palette(3));
    memory.half(kMap + 2, 1 | palette(15));
    memory.half(kMap + 4, 3 | palette(9));
    TextLayer layer;
    layer.map = kMap;
    Line out;
    draw_text(layer, memory.view(), colors.plain(), {}, 0, 256, out);
    CHECK_EQ(out[0], 0x8000 | 0x31);
    CHECK_EQ(out[7], 0x8000 | 0x38);
    CHECK_EQ(out[8], 0x8000 | 0xF1);
    draw_text(layer, memory.view(), colors.both(), {}, 0, 256, out);                // 16 colours know no extended palettes
    CHECK_EQ(out[8], 0x8000 | 0xF1);
    layer.colors256 = true;
    draw_text(layer, memory.view(), colors.plain(), {}, 0, 256, out);
    CHECK_EQ(out[16], 0x8000 | 0xC5);
    draw_text(layer, memory.view(), colors.both(), {}, 0, 256, out);
    CHECK_EQ(out[16], 0x8000 | (0x1000 + 9 * 256 + 0xC5));
    colors.standard[0xC5] = 0x8000;                                                 // black with bit 15 set is black and not a hole
    draw_text(layer, memory.view(), colors.plain(), {}, 0, 256, out);
    CHECK_EQ(out[16], 0x8000);
}

TEST_CASE(scrolling_goes_round) {
    Memory memory(2);
    Colors colors;
    memory.tile(32, false, kTile);
    memory.tile(64, false, "FFFFFFFF");
    for (uint32_t i = 0; i < 32; ++i) memory.half(kMap + i * 2, 1);                 // the first row of the map; the last one has the other tile
    for (uint32_t i = 0; i < 32; ++i) memory.half(kMap + 31 * 64 + i * 2, 2);
    TextLayer layer;
    layer.map = kMap;
    layer.x = 3;
    CHECK_IS(line(layer, memory, colors.plain(), 0), "45678123456781234567812345678123");
    layer.x = 255;
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 10), "8123456781");
    layer.x = 256 + 255;                                                            // nine bits of scroll in a layer of 256
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 10), "8123456781");
    layer.x = 0;
    layer.y = 1;
    CHECK_IS(line(layer, memory, colors.plain(), 6, {}, 10), "9ABCDEF19A");
    CHECK_IS(line(layer, memory, colors.plain(), 247, {}, 10), "FFFFFFFFFF");
    CHECK_IS(line(layer, memory, colors.plain(), 255, {}, 10), "1234567812");
}

// Each block of the map has a tile of its own, all of one colour.
TEST_CASE(the_order_of_the_map_blocks) {
    Memory memory(2);
    Colors colors;
    for (uint32_t n = 1; n <= 4; ++n) {
        memory.fill(n * 32, 32, uint8_t(n * 0x11));
        for (uint32_t i = 0; i < 1024; ++i) memory.half(kMap + (n - 1) * 0x800 + i * 2, n);
    }
    const auto at = [&](uint32_t width, uint32_t height, uint32_t x, uint32_t y) {
        TextLayer layer;
        layer.map = kMap;
        layer.width = width;
        layer.height = height;
        layer.x = x;
        layer.y = y;
        return line(layer, memory, colors.plain(), 0, {}, 1);
    };
    CHECK_IS(at(256, 256, 0, 0) + at(256, 256, 256, 0) + at(256, 256, 0, 256) + at(256, 256, 256, 256), "1111");
    CHECK_IS(at(512, 256, 0, 0) + at(512, 256, 256, 0) + at(512, 256, 0, 256) + at(512, 256, 256, 256), "1212");
    CHECK_IS(at(256, 512, 0, 0) + at(256, 512, 256, 0) + at(256, 512, 0, 256) + at(256, 512, 256, 256), "1122");
    CHECK_IS(at(512, 512, 0, 0) + at(512, 512, 256, 0) + at(512, 512, 0, 256) + at(512, 512, 256, 256), "1234");
    CHECK_IS(at(512, 512, 511, 511) + at(512, 512, 512, 512), "41");
    TextLayer layer;                                                                // a line across the seam between two blocks, and round the layer's end
    layer.map = kMap;
    layer.width = layer.height = 512;
    layer.x = 251;
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 10), "1111122222");
    layer.x = 507;
    layer.y = 300;
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 10), "4444433333");
}

// Blocks count from the edge of the screen, wherever the layer has scrolled to.
TEST_CASE(mosaic_at_odd_scroll) {
    Memory memory(2);
    Colors colors;
    memory.tile(32, false, "12345678 23456781 34567812 45678123 56781234 67812345 78123456 81234567");
    for (uint32_t i = 0; i < 1024; ++i) memory.half(kMap + i * 2, 1);
    TextLayer layer;
    layer.map = kMap;
    layer.x = 3;
    layer.mosaic = true;
    CHECK_IS(line(layer, memory, colors.plain(), 0, {4, 1}, 18), "444488884444888844");
    CHECK_IS(line(layer, memory, colors.plain(), 0, {3, 1}, 18), "444777222555888333");
    CHECK_IS(line(layer, memory, colors.plain(), 0, {16, 1}, 18), "444444444444444444");
    layer.x = 0;
    CHECK_IS(line(layer, memory, colors.plain(), 5, {1, 3}, 8), "45678123");         // lines 3 to 5 are line 3
    layer.y = 1;
    CHECK_IS(line(layer, memory, colors.plain(), 5, {1, 3}, 8), "56781234");
    CHECK_IS(line(layer, memory, colors.plain(), 5, {1, 3, 1}, 8), "67812345");      // the caller counts: one line of the block is above
    CHECK_IS(line(layer, memory, colors.plain(), 5, {1, 3, 0}, 8), "78123456");
    layer.mosaic = false;
    CHECK_IS(line(layer, memory, colors.plain(), 5, {4, 3}, 8), "78123456");
    Line out;                                                                       // the last block may be cut off by the end of the line
    layer.mosaic = true;
    layer.y = 0;
    draw_text(layer, memory.view(), colors.plain(), {7, 1}, 0, 240, out);
    CHECK_LINE(out, 230, "1888888877........");
}

TEST_CASE(what_is_not_there) {
    Memory memory(2);
    Colors colors;
    memory.fill(0, 0x4000, 0x11);
    TextLayer layer;
    layer.map = kMap;
    Line out;
    out.fill(0xFFFF);
    draw_text(layer, memory.view(), colors.plain(), {}, 0, 240, out);                // a line of 240 pixels leaves holes behind it
    CHECK_LINE(out, 236, "1111................");
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 4), "1111");
    layer.tiles = 0x8000;                                                           // two pages: the address starts again at 0
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 4), "1111");
    layer.tiles = 0;
    memory.take_page(1);                                                            // a map that is nowhere reads as zeros: tile 0
    memory.tile(0, false, "12345678");
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 8), "12345678");
    memory.take_page(0);
    CHECK_IS(line(layer, memory, colors.plain(), 0, {}, 8), "........");
    draw_text(layer, View{}, colors.plain(), {}, 0, 256, out);
    CHECK_LINE(out, 0, "........");
}

}  // namespace

TEST_MAIN_BEGIN
RUN(a_tile_lies_in_four_ways);
RUN(where_the_colours_come_from);
RUN(scrolling_goes_round);
RUN(the_order_of_the_map_blocks);
RUN(mosaic_at_odd_scroll);
RUN(what_is_not_there);
TEST_MAIN_END
