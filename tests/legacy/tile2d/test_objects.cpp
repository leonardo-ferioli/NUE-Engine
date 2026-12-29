// Objects: the lines written out by hand.
#include "world.hpp"

using namespace world;

namespace {

constexpr const char* kTile = "12345678 1....... 2....... 3....... 4....... 5....... 6....... 9ABCDEF1";
constexpr const char* kSteps = "12345678 23456781 34567812 45678123 56781234 67812345 78123456 81234567";

struct Scene {
    explicit Scene(const ObjectRules& r = {}, uint32_t pages = 2) : memory(pages), rules(r) {}
    ObjectLine draw(uint32_t y) const {
        ObjectLine out;
        out.fill(ObjectPixel{0xFFFF, 1, 2, true, true});                            // whatever was there goes
        draw_objects(objects.bytes.data(), memory.view(), extended ? colors.both() : colors.plain(), rules, mosaic, y, out);
        return out;
    }
    void solid(uint32_t tile, uint8_t number) { memory.fill(tile * 32, 32, uint8_t(number * 0x11)); }          // of 16 colours
    Memory memory;
    Colors colors;
    Objects objects;
    ObjectRules rules;
    Mosaic mosaic;
    bool extended = false;
};
uint32_t drawn(const ObjectLine& line) {
    uint32_t n = 0;
    for (const ObjectPixel& p : line) n += p.color != 0;
    return n;
}

TEST_CASE(an_object_lies_in_four_ways) {
    for (const uint32_t depth : {0u, kColors256}) {
        Scene s;
        s.memory.tile(64, depth != 0, kTile);
        s.objects.place(0, 10, 20, kSquare, 0, 2, depth);
        CHECK_EQ(drawn(s.draw(19)), 0u);
        CHECK_LINE(s.draw(20), 8, "..12345678..");
        CHECK_LINE(s.draw(21), 8, "..1.........");
        CHECK_LINE(s.draw(27), 8, "..9ABCDEF1..");
        CHECK_EQ(drawn(s.draw(28)), 0u);
        s.objects.place(0, 10, 20, kSquare, 0, 2, depth, kMirrorAcross);
        CHECK_LINE(s.draw(20), 8, "..87654321..");
        s.objects.place(0, 10, 20, kSquare, 0, 2, depth, kMirrorDown);
        CHECK_LINE(s.draw(20), 8, "..9ABCDEF1..");
        CHECK_LINE(s.draw(27), 8, "..12345678..");
        s.objects.place(0, 10, 20, kSquare, 0, 2, depth, kMirrorAcross | kMirrorDown);
        CHECK_LINE(s.draw(20), 8, "..1FEDCBA9..");
        CHECK_LINE(s.draw(21), 8, ".........6..");
    }
}

TEST_CASE(shapes_and_sizes) {
    struct Size { uint32_t shape, size, width, height; };
    constexpr Size sizes[] = {{kSquare, 0, 8, 8}, {kSquare, 1, 16, 16}, {kSquare, 2, 32, 32}, {kSquare, 3, 64, 64}, {kWide, 0, 16, 8}, {kWide, 1, 32, 8}, {kWide, 2, 32, 16},
                              {kWide, 3, 64, 32}, {kTall, 0, 8, 16}, {kTall, 1, 8, 32}, {kTall, 2, 16, 32}, {kTall, 3, 32, 64}, {3, 0, 8, 8}, {3, 3, 8, 8}};
    for (const Size& size : sizes) {
        Scene s;
        s.memory.fill(0, 0x8000, 0x11);
        s.objects.place(3, 40, 30, size.shape, size.size, 0);
        CHECK_EQ(drawn(s.draw(29)), 0u);
        CHECK_EQ(drawn(s.draw(30)), size.width);
        CHECK_EQ(drawn(s.draw(30 + size.height - 1)), size.width);
        CHECK_EQ(drawn(s.draw(30 + size.height)), 0u);
        CHECK_EQ(s.draw(30)[39].color, 0);
        CHECK(s.draw(30)[40].color != 0 && s.draw(30)[40 + size.width - 1].color != 0);
        s.objects.matrix(0, 256, 0, 0, 256);
        s.objects.place(3, 40, 30, size.shape, size.size, 0, kTurned | kDouble);    // the same picture in the middle of twice the area
        CHECK_EQ(drawn(s.draw(30 + size.height / 2 - 1)), 0u);
        CHECK_EQ(drawn(s.draw(30 + size.height / 2)), size.width);
        CHECK_EQ(drawn(s.draw(30 + size.height / 2 + size.height - 1)), size.width);
        CHECK_EQ(drawn(s.draw(30 + size.height / 2 + size.height)), 0u);
        CHECK(s.draw(30 + size.height)[40 + size.width / 2 - 1].color == 0 && s.draw(30 + size.height)[40 + size.width / 2].color != 0);
    }
}

TEST_CASE(where_the_tiles_lie) {
    Scene s;
    s.solid(3, 3), s.solid(4, 4), s.solid(5, 7), s.solid(6, 8), s.solid(7, 9), s.solid(8, 10), s.solid(9, 11), s.solid(35, 5), s.solid(36, 6);
    s.objects.place(0, 0, 0, kSquare, 1, 3);
    CHECK_LINE(s.draw(0), 0, "3333333344444444.");                                  // a sheet of 32 tiles a row
    CHECK_LINE(s.draw(8), 0, "5555555566666666.");
    s.rules.two_dimensional = false;                                                // one after the other
    CHECK_LINE(s.draw(0), 0, "3333333344444444.");
    CHECK_LINE(s.draw(8), 0, "7777777788888888.");
    s.rules.tile_unit = 64;                                                         // from byte 192
    CHECK_LINE(s.draw(0), 0, "8888888899999999.");
    CHECK_LINE(s.draw(8), 0, "AAAAAAAABBBBBBBB.");
    s.objects.place(0, 0, 0, kSquare, 1, 3, 0, kMirrorAcross);                      // mirrored, the tiles change places too
    CHECK_LINE(s.draw(0), 0, "9999999988888888.");
}

TEST_CASE(tiles_of_256_colours) {
    Scene s;
    s.memory.fill(64, 64, 1);
    s.memory.fill(128, 64, 2);
    s.memory.fill(192, 64, 3);
    s.objects.place(0, 0, 0, kWide, 0, 2, kColors256);
    CHECK_LINE(s.draw(4), 0, "1111111122222222.");                                  // numbers still count 32 bytes
    s.objects.place(0, 0, 0, kWide, 0, 3, kColors256);
    CHECK_LINE(s.draw(4), 0, "1111111122222222.");                                  // the sheet of the Game Boy Advance has no odd ones
    s.rules.strict_sheet = false;
    CHECK_LINE(s.draw(0), 0, "1111111122222222.");
    CHECK_LINE(s.draw(4), 0, "2222222233333333.");
    s.rules.strict_sheet = true;
    s.rules.two_dimensional = false;
    CHECK_LINE(s.draw(4), 0, "2222222233333333.");

    s.objects.place(0, 0, 0, kWide, 0, 2, kColors256, 0, palette(9));               // the palette's number counts with extended palettes only
    CHECK_EQ(s.draw(0)[0].color, 0x8001);
    s.extended = true;
    CHECK_EQ(s.draw(0)[0].color, 0x8000 | (0x1000 + 9 * 256 + 1));
    s.objects.place(0, 0, 0, kWide, 0, 2, 0, 0, palette(9));                        // and 16 colours never use those
    CHECK_EQ(s.draw(0)[0].color, 0x8091);
}

TEST_CASE(the_edges_of_the_sheet) {
    Scene s;
    s.solid(0, 5), s.solid(31, 9), s.solid(32, 6), s.solid(992, 7);
    s.objects.place(0, 0, 0, kWide, 0, 31);
    CHECK_LINE(s.draw(0), 0, "9999999955555555.");                                  // Game Boy Advance: the same row from its beginning
    s.rules.strict_sheet = false;
    CHECK_LINE(s.draw(0), 0, "9999999966666666.");
    s.rules.strict_sheet = true;
    s.objects.place(0, 0, 0, kTall, 0, 992);
    CHECK_LINE(s.draw(7), 0, "77777777.");
    CHECK_LINE(s.draw(8), 0, "55555555.");                                          // and below the last row, the first one
}

TEST_CASE(half_outside_on_each_side) {
    Scene s;
    s.memory.tile(32, false, kTile);
    const auto line = [&](int32_t x, int32_t y, uint32_t at) {
        s.objects.place(0, x, y, kSquare, 0, 1);
        return s.draw(at);
    };
    CHECK_LINE(line(-3, 0, 0), 0, "45678...");
    CHECK_LINE(line(-7, 0, 0), 0, "8.......");
    CHECK_EQ(drawn(line(-8, 0, 0)), 0u);
    CHECK_LINE(line(235, 0, 0), 232, "...12345................");
    CHECK_LINE(line(239, 0, 0), 232, ".......1................");
    CHECK_EQ(drawn(line(240, 0, 0)), 0u);
    s.objects.place(0, -3, 0, kSquare, 0, 1, 0, kMirrorAcross);
    CHECK_LINE(s.draw(0), 0, "54321...");
    CHECK_LINE(line(0, 250, 1), 0, "9ABCDEF1.");                                    // six rows above the screen
    CHECK_LINE(line(0, 250, 0), 0, "6........");
    CHECK_EQ(drawn(line(0, 250, 2)), 0u);
    CHECK_EQ(drawn(line(0, 250, 250)), 0u);                                         // Game Boy Advance: only there
    CHECK_EQ(drawn(line(0, 248, 248)), 0u);
    CHECK_LINE(line(0, 247, 247), 0, "12345678.");
    CHECK_LINE(line(0, 152, 159), 0, "9ABCDEF1.");

    s.rules = nintendo_ds_objects();
    s.rules.two_dimensional = false;
    CHECK_LINE(line(252, 0, 0), 248, "....1234");
    CHECK_LINE(line(-4, 0, 0), 0, "5678....");
    CHECK_LINE(line(0, 250, 1), 0, "9ABCDEF1.");
    CHECK_LINE(line(0, 250, 250), 0, "12345678.");
    CHECK_EQ(drawn(line(0, 250, 2)), 0u);
}

TEST_CASE(hidden_ones) {
    Scene s;
    s.memory.fill(0, 0x8000, 0x11);
    s.objects.matrix(0, 256, 0, 0, 256);
    s.objects.place(0, 0, 0, kSquare, 0, 0, kDouble);
    CHECK_EQ(drawn(s.draw(0)), 0u);
    s.objects.place(0, 0, 0, kSquare, 0, 0, kBitmap);                               // no mode of the Game Boy Advance
    CHECK_EQ(drawn(s.draw(0)), 0u);
    s.objects.place(0, 0, 128, kSquare, 3, 0, kTurned | kDouble);                   // 128 lines from line 128 on: the Game Boy Advance takes it to be above the screen
    CHECK_EQ(drawn(s.draw(159)) + drawn(s.draw(160)) + drawn(s.draw(0)), 0u);
    s.rules = nintendo_ds_objects();
    CHECK_EQ(drawn(s.draw(159)), 0u);
    CHECK_EQ(drawn(s.draw(160)), 64u);
}

TEST_CASE(bitmap_modes_of_the_game_boy_advance) {
    Scene s;
    s.solid(511, 1), s.solid(512, 2);
    s.objects.place(0, 0, 0, kSquare, 0, 511);
    s.objects.place(1, 8, 0, kSquare, 0, 512);
    CHECK_LINE(s.draw(0), 0, "1111111122222222.");
    s.rules.first_tile = 512;
    CHECK_LINE(s.draw(0), 0, "........22222222.");
    s.objects.matrix(0, 256, 0, 0, 256);
    s.objects.place(0, 0, 0, kSquare, 0, 511, kTurned);
    CHECK_LINE(s.draw(0), 0, "........22222222.");
}

TEST_CASE(turned_ones) {
    Scene s;
    s.memory.tile(32, false, kSteps);
    const auto turn = [&](int32_t dx, int32_t dmx, int32_t dy, int32_t dmy, uint32_t first = 0) {
        s.objects.matrix(5, dx, dmx, dy, dmy);
        s.objects.place(0, 2, 10, kSquare, 0, 1, kTurned | first, matrix(5));
    };
    turn(256, 0, 0, 256);
    CHECK_LINE(s.draw(10), 0, "..12345678..");
    CHECK_LINE(s.draw(17), 0, "..81234567..");
    turn(256, 0, 0, 256, kDouble);
    CHECK_EQ(drawn(s.draw(13)), 0u);
    CHECK_LINE(s.draw(14), 0, "......12345678......");
    CHECK_LINE(s.draw(21), 0, "......81234567......");
    CHECK_EQ(drawn(s.draw(22)), 0u);
    turn(128, 0, 0, 128, kDouble);                                                  // twice as large, in an area that has room for it
    CHECK_LINE(s.draw(10), 0, "..1122334455667788..");
    CHECK_LINE(s.draw(11), 0, "..1122334455667788..");
    CHECK_LINE(s.draw(12), 0, "..2233445566778811..");
    turn(128, 0, 0, 128);                                                           // and in one that has not: its middle, from row 2 on
    CHECK_LINE(s.draw(10), 0, "..55667788..");
    turn(512, 0, 0, 512);                                                           // half as large
    CHECK_EQ(drawn(s.draw(11)), 0u);
    CHECK_LINE(s.draw(12), 0, "....1357....");
    CHECK_LINE(s.draw(13), 0, "....3571....");
    turn(-256, 0, 0, 256);                                                          // the middle is between pixels: turned by half, one row is lost
    CHECK_LINE(s.draw(10), 0, "...8765432..");
    turn(0, 256, -256, 0);
    CHECK_LINE(s.draw(10), 0, "...8765432..");
    CHECK_LINE(s.draw(11), 0, "...1876543..");
    s.objects.matrix(24, 256, 0, 0, 256);                                           // what mirrors others is part of the matrix' number here
    s.objects.place(0, 2, 10, kSquare, 0, 1, kTurned, matrix(24));
    CHECK_LINE(s.draw(10), 0, "..12345678..");
    s.objects.place(0, -4, 10, kSquare, 0, 1, kTurned, matrix(24));
    CHECK_LINE(s.draw(10), 0, "5678....");
}

TEST_CASE(who_is_in_front) {
    for (const bool by_priority : {false, true}) {
        Scene s;
        s.rules.order_by_priority = by_priority;
        s.solid(1, 1), s.solid(2, 2);
        s.objects.place(0, 4, 0, kSquare, 0, 1, 0, 0, priority(1));
        s.objects.place(1, 0, 0, kSquare, 0, 2, 0, 0, priority(1));
        CHECK_LINE(s.draw(0), 0, "222211111111.");                                  // the same priority: the first one
        s.objects.place(1, 0, 0, kSquare, 0, 2, 0, 0, priority(0));
        CHECK_LINE(s.draw(0), 0, "222222221111.");
        CHECK_EQ(s.draw(0)[7].priority, 0);
        CHECK_EQ(s.draw(0)[8].priority, 1);
        CHECK_EQ(s.draw(0)[12].priority, 4);
    }
}

// Object 0 fills the place at priority 2, object 1 has a hole there at priority 1, and object 2 fills it at priority 1.
TEST_CASE(holes_give_their_priority) {
    Scene s;
    s.solid(1, 1), s.solid(3, 3);
    s.memory.tile(64, false, "2222.... 2222.... 2222.... 2222.... 2222.... 2222.... 2222.... 2222....");
    s.objects.place(0, 0, 0, kSquare, 0, 1, 0, 0, priority(2));
    s.objects.place(1, 0, 0, kSquare, 0, 2, 0, 0, priority(1));
    CHECK_LINE(s.draw(0), 0, "22221111.");
    CHECK_EQ(s.draw(0)[0].priority, 1);
    CHECK_EQ(s.draw(0)[4].priority, 1);
    s.objects.place(2, 0, 0, kSquare, 0, 3, 0, 0, priority(1));
    CHECK_LINE(s.draw(0), 0, "22221111.");
    s.objects.place(1, 0, 0, kSquare, 0, 2, kCutsWindow, 0, priority(1));           // the holes of the object window as well
    CHECK_LINE(s.draw(0), 0, "33331111.");
    s.rules.order_by_priority = true;
    CHECK_LINE(s.draw(0), 0, "33333333.");
    s.objects.place(1, 0, 0, kSquare, 0, 2, 0, 0, priority(1));
    CHECK_LINE(s.draw(0), 0, "22223333.");
    s.objects.place(2, 0, 0, kSquare, 0, 3, 0, 0, priority(3));
    CHECK_EQ(s.draw(0)[4].priority, 2);
}

TEST_CASE(blended_and_window_objects) {
    Scene s;
    s.solid(1, 1), s.solid(2, 2);
    s.memory.tile(96, false, "3333....");
    s.objects.place(0, 0, 0, kSquare, 0, 3, kCutsWindow);
    s.objects.place(1, 2, 0, kSquare, 0, 1, kBlended, 0, priority(3));
    s.objects.place(2, 8, 0, kSquare, 0, 2, 0, 0, priority(3));
    const ObjectLine line = s.draw(0);
    CHECK_LINE(line, 0, "..11111111222222.");                                       // the object window has no colours, and hides nobody
    for (uint32_t x = 0; x < 20; ++x) {
        CHECK_EQ(line[x].window, x < 4);
        CHECK_EQ(line[x].blended, x >= 2 && x < 10);
        CHECK_EQ(line[x].alpha, 0);
    }
}

TEST_CASE(bitmap_objects) {
    Scene s(nintendo_ds_objects(), 8);
    s.rules.bitmap_unit = 128;
    for (uint32_t x = 0; x < 8; ++x) {
        s.memory.half(256 + x * 2, (x == 3 ? 0u : 0x8000u) | (x + 1));              // number 2 in units of 128 bytes; the fourth pixel is not there
        s.memory.half(256 + 16 + x * 2, 0x8000 | (x + 8));                          // its second row
    }
    s.objects.place(0, 5, 0, kSquare, 0, 2, kBitmap, 0, palette(15));
    CHECK_LINE(s.draw(0), 4, ".123.5678.");
    CHECK_LINE(s.draw(1), 4, ".89ABCDEF.");
    CHECK_EQ(s.draw(0)[5].alpha, 16);
    CHECK(!s.draw(0)[5].blended);
    s.objects.place(0, 5, 0, kSquare, 0, 2, kBitmap, kMirrorAcross, palette(4));
    CHECK_LINE(s.draw(0), 4, ".8765.321.");
    CHECK_EQ(s.draw(0)[5].alpha, 5);
    CHECK_EQ(s.draw(0)[9].alpha, 0);
    s.objects.place(0, 5, 0, kSquare, 0, 2, kBitmap, kMirrorDown, palette(4));
    CHECK_LINE(s.draw(6), 4, ".89ABCDEF.");
    s.objects.place(0, 5, 0, kSquare, 0, 2, kBitmap, 0, palette(0));                // alpha 0 is nothing at all
    CHECK_EQ(drawn(s.draw(0)), 0u);
    s.objects.matrix(1, 128, 0, 0, 128);
    s.objects.place(0, 5, 0, kSquare, 0, 2, kBitmap | kTurned | kDouble, matrix(1), palette(4));
    CHECK_LINE(s.draw(1), 4, ".112233..55667788.");
    s.rules.bitmap_unit = 256;
    s.objects.place(0, 5, 0, kSquare, 0, 1, kBitmap, 0, palette(4));
    CHECK_LINE(s.draw(0), 4, ".123.5678.");

    s.rules.bitmap_unit = 0;                                                        // sheets: a number for each 8 x 8 pixels, 16 or 32 in a row
    s.memory.half((8 * 128 + 24) * 2, 0x800A);
    s.memory.half((9 * 128 + 24 + 7) * 2, 0x800B);
    s.objects.place(0, 0, 0, kSquare, 0, 16 + 3, kBitmap, 0, palette(4));
    CHECK_LINE(s.draw(0), 0, "A.......");
    CHECK_LINE(s.draw(1), 0, ".......B");
    s.rules.bitmap_sheet = 256;
    s.memory.half((16 * 256 + 40) * 2, 0x800C);
    s.memory.half((17 * 256 + 40 + 7) * 2, 0x800D);
    s.objects.place(0, 0, 0, kSquare, 0, 64 + 5, kBitmap, 0, palette(4));
    CHECK_LINE(s.draw(0), 0, "C.......");
    CHECK_LINE(s.draw(1), 0, ".......D");
}

TEST_CASE(mosaic_down) {
    Scene s;
    s.memory.tile(32, false, kSteps);
    s.mosaic = {1, 4};
    s.objects.place(0, 0, 20, kSquare, 0, 1, kMosaic);
    CHECK_LINE(s.draw(20), 0, "12345678.");
    CHECK_LINE(s.draw(23), 0, "12345678.");
    CHECK_LINE(s.draw(24), 0, "56781234.");
    CHECK_LINE(s.draw(27), 0, "56781234.");
    CHECK_EQ(drawn(s.draw(28)), 0u);
    s.objects.place(0, 0, 18, kSquare, 0, 1, kMosaic);                              // a block that began above it
    CHECK_LINE(s.draw(19), 0, "12345678.");
    CHECK_LINE(s.draw(23), 0, "34567812.");
    CHECK_LINE(s.draw(25), 0, "78123456.");
    s.objects.place(0, 0, 20, kSquare, 0, 1, kMosaic, kMirrorDown);
    CHECK_LINE(s.draw(23), 0, "81234567.");
    s.objects.place(0, 0, 20, kSquare, 0, 1);
    CHECK_LINE(s.draw(23), 0, "45678123.");
    s.mosaic.row = 1;                                                               // the caller counts
    s.objects.place(0, 0, 20, kSquare, 0, 1, kMosaic);
    CHECK_LINE(s.draw(23), 0, "34567812.");
}

TEST_CASE(mosaic_across) {
    Scene s;
    s.memory.tile(32, false, kSteps);
    s.memory.tile(64, false, "1...2...");
    s.solid(3, 15);
    s.mosaic = {4, 1};
    s.objects.place(0, 2, 0, kSquare, 0, 1, kMosaic);
    CHECK_LINE(s.draw(0), 0, "..11333377..");                                       // blocks count from the edge of the screen, and the object gets no wider
    s.objects.place(1, 10, 0, kSquare, 0, 3);
    CHECK_LINE(s.draw(0), 0, "..11333377FFFFFFFF..");                               // one without mosaic beside it stays as it is
    s.objects.place(1, 5, 0, kSquare, 0, 3);
    CHECK_LINE(s.draw(0), 0, "..11333377FFF..");
    s.objects.place(1, 5, 0, kSquare, 0, 3, kMosaic, 0, priority(0));
    s.objects.place(0, 2, 0, kSquare, 0, 1, kMosaic, 0, priority(1));
    CHECK_LINE(s.draw(0), 0, "..113FFFFFFFF..");                                    // what stands further in front begins where it begins
    s.objects.place(1, 0, 8, kSquare, 0, 0);
    s.objects.place(0, 0, 0, kSquare, 0, 2, kMosaic);
    CHECK_LINE(s.draw(0), 0, "11112222....");                                       // the holes of the picture are filled
    s.objects.place(0, 0, 0, kSquare, 0, 2, kCutsWindow | kMosaic);                 // the object window knows none
    const ObjectLine line = s.draw(0);
    for (uint32_t x = 0; x < 12; ++x) CHECK_EQ(line[x].window, x == 0 || x == 4);
}

TEST_CASE(time_runs_out) {
    Scene s;
    for (uint32_t row = 0; row < 8; ++row)
        for (uint32_t i = 0; i < 8; ++i) s.solid(row * 32 + i, 1);                  // 64 x 64 of colour 1; from tile 512 on, nothing
    for (uint32_t n = 0; n < 18; ++n) s.objects.place(n, 0, 0, kSquare, 3, 512);
    s.objects.place(18, 100, 0, kSquare, 3, 0);
    s.objects.place(19, 0, 0, kSquare, 3, 0);
    ObjectLine line = s.draw(0);                                                    // 1,210 - 18 x 64: the 19th has time for 58 pixels
    CHECK_EQ(drawn(line), 58u);
    CHECK(line[100].color != 0 && line[157].color != 0 && line[158].color == 0);
    s.rules.cycles = 954;                                                           // with H-blank left free
    CHECK_EQ(drawn(s.draw(0)), 0u);
    s.rules.cycles = 0;
    CHECK_EQ(drawn(s.draw(0)), 128u);
    s.rules.cycles = 1210;
    for (uint32_t n = 0; n < 18; ++n) s.objects.place(n, -33, 0, kSquare, 3, 512);  // what lies left of the screen is free, by pairs of pixels: 32 each
    line = s.draw(0);
    CHECK_EQ(drawn(line), 128u);
    for (uint32_t n = 0; n < 18; ++n) s.objects.place(n, 230, 0, kSquare, 3, 512);  // what lies right of it is not
    CHECK_EQ(drawn(s.draw(0)), 58u);

    s.objects.matrix(0, 256, 0, 0, 256);                                            // turned: 10 + 2 x 64
    for (uint32_t n = 0; n < 8; ++n) s.objects.place(n, 0, 0, kSquare, 3, 512, kTurned);
    s.objects.place(8, 100, 0, kSquare, 3, 0, kTurned);
    line = s.draw(0);                                                               // 1,210 - 8 x 138 - 10 = 96, for 48 pixels
    CHECK_EQ(drawn(line), 48u);
    CHECK(line[147].color != 0 && line[148].color == 0);

    s.objects = Objects();                                                          // looking at the ones before it takes 2 cycles each
    s.objects.place(127, 0, 0, kSquare, 0, 0);
    CHECK_EQ(drawn(s.draw(0)), 8u);
    s.rules.cycles = 127 * 2 + 5;
    CHECK_EQ(drawn(s.draw(0)), 5u);
    s.rules.cycles = 127 * 2;
    CHECK_EQ(drawn(s.draw(0)), 0u);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(an_object_lies_in_four_ways);
RUN(shapes_and_sizes);
RUN(where_the_tiles_lie);
RUN(tiles_of_256_colours);
RUN(the_edges_of_the_sheet);
RUN(half_outside_on_each_side);
RUN(hidden_ones);
RUN(bitmap_modes_of_the_game_boy_advance);
RUN(turned_ones);
RUN(who_is_in_front);
RUN(holes_give_their_priority);
RUN(blended_and_window_objects);
RUN(bitmap_objects);
RUN(mosaic_down);
RUN(mosaic_across);
RUN(time_runs_out);
TEST_MAIN_END
