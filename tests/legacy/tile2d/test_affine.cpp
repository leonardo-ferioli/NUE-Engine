// Layers that are turned and scaled: the four kinds of surface, their borders, and references at the ends of what 28 bits hold.
#include "world.hpp"

using namespace world;

namespace {

constexpr uint32_t kMap = 0x4000;
constexpr const char* kTile = "12345678 1....... 2....... 3....... 4....... 5....... 6....... 9ABCDEF1";

Line draw(const AffineLayer& layer, const Memory& memory, const Palette& colors, Mosaic mosaic = {}, uint32_t width = 256) {
    Line out;
    out.fill(0xFFFF);
    draw_affine(layer, memory.view(), colors, mosaic, width, out);
    return out;
}

// A layer of 128 x 128 whose first tile is kTile and whose last one, at the lower right, is all of number 0xE.
struct Tiled {
    Tiled() : memory(2) {
        memory.tile(64, true, kTile);
        memory.fill(128, 64, 0xE);
        memory.bytes[kMap] = 1;
        memory.bytes[kMap + 255] = 2;
        layer.map = kMap;
    }
    Memory memory;
    Colors colors;
    AffineLayer layer;
};

TEST_CASE(a_layer_as_it_lies) {
    Tiled t;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.both()), 0, "12345678....");
    t.layer.y = 7 << 8;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "9ABCDEF1....");
    t.layer.y = 127 << 8;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 116, "....EEEEEEEE....");    // and nothing behind it: the layer ends at 128
    t.layer.wrap = true;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 244, "....EEEEEEEE");
    t.layer.y = 128 << 8;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "12345678....");
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 128, "12345678....");
}

TEST_CASE(borders) {
    Tiled t;
    t.layer.x = -(4 << 8);
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "....12345678....");
    t.layer.x = -1;                                                                 // a 256th of a pixel to the left of it is outside
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, ".1234567");
    t.layer.x = 0;
    t.layer.y = -1;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "............");
    t.layer.wrap = true;                                                            // ... or, when it repeats, on its last row
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 116, "....EEEEEEEE....");
    t.layer.x = -(4 << 8);
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "EEEE........");
    t.layer.wrap = false;
    t.layer.y = 128 << 8;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "............");
}

TEST_CASE(steps) {
    Tiled t;
    t.layer.dx = 128;                                                               // twice as large
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "1122334455667788....");
    t.layer.dx = 512;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "1357....");
    t.layer.dx = -256;                                                              // from right to left
    t.layer.x = 7 << 8;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "87654321....");
    t.layer.dx = 0;                                                                 // down
    t.layer.dy = 256;
    t.layer.x = 0;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "11234569....");
    t.layer.dx = 256;                                                               // along the diagonal
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "1......1....");
    t.layer.dx = 85;                                                                // a third, with what the fraction loses
    t.layer.dy = 0;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "1111222333444555666777888...");
}

TEST_CASE(the_ends_of_the_reference_registers) {
    Tiled t;
    t.layer.x = -(1 << 27);
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "............");
    t.layer.x = (1 << 27) - 1;
    t.layer.dx = 32767;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "............");
    t.layer.wrap = true;                                                            // -2^27 is a multiple of the size
    t.layer.x = -(1 << 27);
    t.layer.dx = 256;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "12345678....");
    t.layer.x = -(1 << 27) + (125 << 8) + 255;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain()), 0, "...12345678....");
}

TEST_CASE(maps_of_16_bits) {
    Memory memory(2);
    Colors colors;
    memory.tile(64, true, kTile);
    memory.half(kMap, 1 | palette(2));
    memory.half(kMap + 2, 1 | 0x400 | palette(3));
    memory.half(kMap + 4, 1 | 0x800);
    memory.half(kMap + 6, 1 | 0xC00);
    memory.half(kMap + 32 * 2, 1);                                                  // the first tile of the second row: 32 entries a row in a layer of 256
    AffineLayer layer;
    layer.surface = Surface::Tiles16;
    layer.map = kMap;
    layer.width = layer.height = 256;
    CHECK_LINE(draw(layer, memory, colors.plain()), 0, "12345678876543219ABCDEF11FEDCBA9....");
    CHECK_EQ(draw(layer, memory, colors.plain())[0], 0x8000 | 1);
    CHECK_EQ(draw(layer, memory, colors.both())[0], 0x8000 | 0x1201);
    CHECK_EQ(draw(layer, memory, colors.both())[8], 0x8000 | 0x1308);
    layer.y = 8 << 8;
    CHECK_LINE(draw(layer, memory, colors.plain()), 0, "12345678....");
}

TEST_CASE(bitmaps_of_the_game_boy_advance) {
    Memory memory(8);
    Colors colors;
    AffineLayer layer;
    layer.surface = Surface::Bitmap8;
    layer.tiles = 0xA000;                                                           // the second page
    layer.width = 240;
    layer.height = 160;
    memory.bytes[0xA000] = 0x21;
    memory.bytes[0xA000 + 239] = 0x22;
    memory.bytes[0xA000 + 240] = 0x23;
    memory.bytes[0xA000 + 240 * 160 - 1] = 0x24;
    CHECK_EQ(draw(layer, memory, colors.both(), {}, 240)[0], 0x8000 | 0x21);        // bitmaps know no extended palettes
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 0, "1...");
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 236, "...2............");
    layer.y = 1 << 8;
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 0, "3...");
    layer.y = 159 << 8;
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 236, "...4............");
    layer.wrap = true;                                                              // a size that is no power of two repeats as well
    layer.x = -(1 << 8);
    layer.y = -(1 << 8);
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 0, "4...");
    layer.y = 160 << 8;
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 0, "21..");

    layer = {};
    layer.surface = Surface::Bitmap15;
    layer.width = 160;
    layer.height = 128;
    memory.half(0, 0x7FFF);
    memory.half(2, 0x8003);
    memory.half(160 * 2, 0x0005);
    const Line first = draw(layer, memory, colors.plain(), {}, 240);
    CHECK_EQ(first[0], 0xFFFF);
    CHECK_EQ(first[1], 0x8003);
    CHECK_EQ(first[2], 0x8000);                                                     // black is a colour here
    CHECK_LINE(first, 158, "00....");
    layer.y = 1 << 8;
    CHECK_LINE(draw(layer, memory, colors.plain(), {}, 240), 0, "500");
}

TEST_CASE(bitmaps_of_the_nintendo_ds) {
    Memory memory(32);                                                              // 512 KiB
    Colors colors;
    AffineLayer layer;
    layer.surface = Surface::Bitmap15;
    layer.width = layer.height = 128;
    layer.tiles = 0x4000;
    layer.alpha_bit = true;
    memory.half(0x4000, 0x7FFF);
    memory.half(0x4002, 0x8003);
    memory.half(0x4004, 0x8000);
    CHECK_LINE(draw(layer, memory, colors.plain()), 0, ".30.....");
    layer = {};                                                                     // the large one fills the whole memory
    layer.surface = Surface::Bitmap8;
    layer.width = 512;
    layer.height = 1024;
    memory.bytes[512 * 1024 - 1] = 7;
    memory.bytes[512 * 1023] = 8;
    layer.x = 508 << 8;
    layer.y = 1023 << 8;
    CHECK_LINE(draw(layer, memory, colors.plain()), 0, "...7....");
    layer.wrap = true;
    CHECK_LINE(draw(layer, memory, colors.plain()), 0, "...78...");
    memory.take_page(31);
    CHECK_LINE(draw(layer, memory, colors.plain()), 0, "........");
}

TEST_CASE(mosaic_across_the_line) {
    Tiled t;
    t.layer.x = 1 << 8;
    t.layer.mosaic = true;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain(), {3, 9}), 0, "222555888......");    // the height is the caller's business
    t.layer.mosaic = false;
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain(), {3, 9}), 0, "2345678........");
    t.layer.mosaic = true;
    t.layer.x = -(1 << 8);                                                          // a hole at the head of a block is a whole block of nothing
    CHECK_LINE(draw(t.layer, t.memory, t.colors.plain(), {3, 1}), 0, "...333666......");
}

}  // namespace

TEST_MAIN_BEGIN
RUN(a_layer_as_it_lies);
RUN(borders);
RUN(steps);
RUN(the_ends_of_the_reference_registers);
RUN(maps_of_16_bits);
RUN(bitmaps_of_the_game_boy_advance);
RUN(bitmaps_of_the_nintendo_ds);
RUN(mosaic_across_the_line);
TEST_MAIN_END
