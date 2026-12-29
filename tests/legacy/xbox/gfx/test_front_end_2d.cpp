// The classes beside the 3D class: rectangles and lines of memory, what bounds and blends them, and which of them go through the renderer because it has drawn there.
#include "chip_guest.hpp"
#include "kelvin/front_end.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

static std::vector<uint32_t> words;
static void say(uint32_t subchannel, uint32_t method, std::initializer_list<uint32_t> values) { words.push_back(methods(subchannel, method, uint32_t(values.size()))); words.insert(words.end(), values); }
static void run(ChipGuest& g) { g.chip.run(words); words.clear(); }

enum : uint32_t { kCopies = 1, kSurfaces, kBlits, kValues, kRectangles = 6 };       // subchannels of these tests
static void surfaces(uint32_t format, uint32_t source, uint32_t source_pitch, uint32_t destination, uint32_t destination_pitch) {
    say(kSurfaces, 0, {0x62});
    say(kSurfaces, 0x184, {1, 1});
    say(kSurfaces, 0x300, {format, source_pitch | destination_pitch << 16, source, destination});
}
static void blit(uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t width, uint32_t height) { say(kBlits, 0x300, {x | y << 16, to_x | to_y << 16, width | height << 16}); }
// The 3D class has drawn 16 by 16 pixels of 32 bits at 0x40000, with a depth buffer at 0x50000.
static void draw_somewhere(ChipGuest& g) {
    say(0, kClipX, {16 << 16, 16 << 16, 0x128, 0x00400040, 0x40000, 0x50000});
    say(0, kClear, {0xF0});
    run(g);
}
static uint8_t pattern(uint32_t at) { return uint8_t(at * 7 + (at >> 8) * 13 + 1); }
static void fill(ChipGuest& g, uint32_t at, uint32_t bytes) { for (uint32_t n = 0; n < bytes; ++n) g.machine.bytes[at + n] = pattern(at + n); }

TEST_CASE(image_blits) {
    const struct { uint32_t format, pixel; } formats[] = {{1, 1}, {4, 2}, {2, 2}, {0xA, 4}, {7, 4}, {0xB, 4}};
    for (const auto& f : formats) {
        ChipGuest g(false);
        fill(g, 0x20000, 0x1000);
        surfaces(f.format, 0x20000, 64, 0x30000, 128);
        say(kBlits, 0, {0x9F});
        say(kBlits, 0x2FC, {3});
        blit(2, 1, 4, 2, 5, 3);
        run(g);
        unsigned wrong = 0;
        for (uint32_t y = 0; y < 8; ++y)
            for (uint32_t x = 0; x < 128; ++x) {
                const bool inside = y >= 2 && y < 5 && x >= 4 * f.pixel && x < 9 * f.pixel;
                const uint8_t expected = inside ? pattern(0x20000 + (y - 1) * 64 + x - 2 * f.pixel) : 0;
                if (g.machine.bytes[0x30000 + y * 128 + x] != expected) ++wrong;
            }
        CHECK_EQ(wrong, 0u);
        CHECK(g.renderer.calls.empty());
        CHECK(g.machine.logged.empty());
    }
}

TEST_CASE(clip_rectangle) {
    ChipGuest g(false);
    fill(g, 0x20000, 0x1000);
    surfaces(0xA, 0x20000, 64, 0x30000, 64);
    say(kValues, 0, {0x19});
    say(kValues, 0x300, {3 | 1 << 16, 4 | 2 << 16});                // from (3, 1), 4 by 2
    say(kBlits, 0, {0x9F});
    say(kBlits, 0x188, {1});
    say(kBlits, 0x2FC, {3});
    blit(0, 0, 1, 0, 8, 8);
    run(g);
    unsigned wrong = 0;
    for (uint32_t y = 0; y < 10; ++y)
        for (uint32_t x = 0; x < 64; ++x) {
            const bool inside = y >= 1 && y < 3 && x >= 12 && x < 28;
            if (g.machine.bytes[0x30000 + y * 64 + x] != (inside ? pattern(0x20000 + y * 64 + x - 4) : 0)) ++wrong;
        }
    CHECK_EQ(wrong, 0u);
    blit(0, 0, 20, 20, 8, 8);                                       // all of it outside
    say(kBlits, 0x188, {0});                                        // and without one
    blit(0, 0, 0, 0, 2, 1);
    run(g);
    CHECK_EQ(g.machine.bytes[0x30000 + 20 * 64], 0);
    CHECK_EQ(g.machine.bytes[0x30000 + 7], pattern(0x20007));
}

TEST_CASE(blending) {
    ChipGuest g(false);
    const auto once = [&](uint32_t beta) {
        g.ram32(0x20000, 0xFF640A00);
        g.ram32(0x30000, 0x00C81414);
        surfaces(0xA, 0x20000, 64, 0x30000, 64);
        say(kValues, 0, {0x12});
        say(kValues, 0x300, {beta});
        say(kBlits, 0, {0x9F});
        say(kBlits, 0x2FC, {2});
        blit(0, 0, 0, 0, 1, 1);
        run(g);
        return g.ram32(0x30000);
    };
    CHECK_EQ(once(0), 0x00C81414u);
    CHECK_EQ(once(0x80000000), 0x00C81414u);                        // a negative factor is none
    CHECK_EQ(once(0x7F800000), 0xFF640A00u);
    const uint32_t half = once(0x40000000);                         // 128 of 255
    CHECK_NEAR(half >> 24, 128, 1);
    CHECK_NEAR(half >> 16 & 0xFF, 150, 1);
    CHECK_NEAR(half >> 8 & 0xFF, 15, 1);
    CHECK_NEAR(half & 0xFF, 10, 1);
    CHECK(g.machine.logged.empty());
}

// A picture that scrolls: source and destination in one surface, one over the other.
TEST_CASE(over_itself) {
    for (const int by : {-2, 2}) {
        ChipGuest g(false);
        fill(g, 0x20000, 0x400);
        surfaces(0xA, 0x20000, 64, 0x20000, 64);
        say(kBlits, 0, {0x9F});
        say(kBlits, 0x2FC, {3});
        const uint32_t from = by < 0 ? 2 : 0, to = by < 0 ? 0 : 2;
        blit(0, from, 0, to, 16, 10);
        run(g);
        unsigned wrong = 0;
        for (uint32_t n = 0; n < 640; ++n) if (g.machine.bytes[0x20000 + to * 64 + n] != pattern(0x20000 + from * 64 + n)) ++wrong;
        CHECK_EQ(wrong, 0u);
    }
}

TEST_CASE(where_the_renderer_has_drawn) {
    ChipGuest g(false);
    draw_somewhere(g);
    fill(g, 0x20000, 0x400);
    say(kBlits, 0, {0x9F});
    say(kBlits, 0x2FC, {3});
    surfaces(0xA, 0x20000, 64, 0x30000, 64);
    blit(0, 0, 0, 0, 16, 16);
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Blit), 0u);
    CHECK_EQ(g.machine.bytes[0x30005], pattern(0x20005));
    // out of the drawn surface: the renderer has the newest pixels
    surfaces(0xA, 0x40000, 64, 0x60000, 128);
    blit(1, 2, 3, 4, 5, 6);
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Blit), 1u);
    if (const Call* c = g.renderer.last(Asked::Blit)) {
        const Blit& b = c->blit;
        CHECK(b.source == 0x40000 && b.source_pitch == 64 && b.destination == 0x60000 && b.destination_pitch == 128 && b.format == 0xA && b.operation == 3);
        CHECK(b.x == 1 && b.y == 2 && b.to_x == 3 && b.to_y == 4 && b.width == 5 && b.height == 6);
    }
    CHECK_EQ(g.machine.bytes[0x60000 + 4 * 128 + 12], 0);
    // and where that went there are drawn pixels now, too
    surfaces(0xA, 0x60000, 128, 0x70000, 64);
    blit(3, 4, 0, 0, 5, 6);
    // into the drawn surface
    surfaces(0xA, 0x20000, 64, 0x40000, 64);
    blit(0, 0, 0, 0, 1, 1);
    // into its depth buffer, with the class that copies lines
    say(kCopies, 0, {0x39});
    say(kCopies, 0x184, {1, 1});
    say(kCopies, 0x30C, {0x20000, 0x50010, 0, 0, 16, 1, 0x101, 0});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Blit), 4u);
    if (const Call* c = g.renderer.last(Asked::Blit)) CHECK(c->blit.format == 1 && c->blit.source == 0x20000 && c->blit.destination == 0x50010 && c->blit.width == 16 && c->blit.height == 1);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(rectangles) {
    ChipGuest g(false);
    surfaces(0xA, 0, 64, 0x30000, 64);
    say(kRectangles, 0, {0x4A});
    say(kRectangles, 0x2FC, {3, 3});                                // copy, colours of 32 bits
    say(kRectangles, 0x3FC, {0x11223344, 2 << 16 | 1, 3 << 16 | 2});       // at (2, 1), 3 by 2: x is in the high half here
    run(g);
    unsigned wrong = 0;
    for (uint32_t y = 0; y < 6; ++y) for (uint32_t x = 0; x < 16; ++x) if (g.ram32(0x30000 + y * 64 + 4 * x) != (x >= 2 && x < 5 && y >= 1 && y < 3 ? 0x11223344u : 0)) ++wrong;
    CHECK_EQ(wrong, 0u);
    // 16 bits per pixel, the form with corners and a clip rectangle: y is in the high half
    surfaces(4, 0, 64, 0x34000, 64);
    say(kRectangles, 0x5F4, {1 | 1 << 16, 5 | 9 << 16, 0x00FF8040, 0 | 0 << 16, 4 | 3 << 16});
    run(g);
    const uint32_t color = 0x1Fu << 11 | 0x20u << 5 | 0x08u;
    wrong = 0;
    for (uint32_t y = 0; y < 6; ++y)
        for (uint32_t x = 0; x < 16; ++x) {
            const uint32_t at = 0x34000 + y * 64 + 2 * x, pixel = g.machine.bytes[at] | uint32_t(g.machine.bytes[at + 1]) << 8;
            if (pixel != (x >= 1 && x < 4 && y >= 1 && y < 3 ? color : 0)) ++wrong;
        }
    CHECK_EQ(wrong, 0u);
    CHECK(g.renderer.calls.empty());
    // on a drawn surface: a clear of a part of it, of the whole colour
    draw_somewhere(g);
    surfaces(0xA, 0, 64, 0x40000, 64);
    say(kRectangles, 0x3FC, {0x55667788, 2 << 16 | 1, 3 << 16 | 2});
    run(g);
    CHECK_EQ(g.renderer.count(Asked::Clear), 2u);
    const Call* c = g.renderer.last(Asked::Clear);
    if (!c) return;
    const KelvinState& s = *c->state;
    CHECK_EQ(c->value, 0xF0u);
    CHECK_EQ(s.get(kColorClearValue), 0x55667788u);
    CHECK(s.get(kClearRectX) == (2 | 4 << 16) && s.get(kClearRectY) == (1 | 2 << 16));
    CHECK(color_span(s).base == 0x40000 && s.get(kSurfaceFormat) == 0x108 && (s.get(kSurfacePitch) & 0xFFFF) == 64);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(lines_of_bytes) {
    ChipGuest g(false);
    fill(g, 0x20000, 0x1000);
    say(kCopies, 0, {0x39});
    say(kCopies, 0x184, {1, 1});
    say(kCopies, 0x30C, {0x20003, 0x30001, 100, 50, 21, 4, 0x101, 0});
    run(g);
    unsigned wrong = 0;
    for (uint32_t y = 0; y < 5; ++y) for (uint32_t x = 0; x < 50; ++x) if (g.machine.bytes[0x30000 + 50 * y + x] != (y < 4 && x >= 1 && x < 22 ? pattern(0x20002 + 100 * y + x) : 0)) ++wrong;
    CHECK_EQ(wrong, 0u);
    // every fourth byte taken out, and every second one filled
    say(kCopies, 0x30C, {0x20000, 0x38000, 0, 0, 8, 1, 0x204, 0});
    run(g);
    for (uint32_t n = 0; n < 8; ++n) { CHECK_EQ(g.machine.bytes[0x38000 + 2 * n], pattern(0x20000 + 4 * n)); CHECK_EQ(g.machine.bytes[0x38001 + 2 * n], 0); }
    CHECK(g.machine.logged.empty());
    // from memory that is not there: said, and the next one is done
    say(kCopies, 0x30C, {0x07000000, 0x39000, 0, 0, 8, 1, 0x101, 0});
    say(kCopies, 0x30C, {0x20000, 0x39000, 0, 0, 8, 1, 0x101, 0});
    run(g);
    CHECK_EQ(g.machine.logged.size(), size_t(1));
    CHECK_EQ(g.machine.bytes[0x39007], pattern(0x20007));
}

// The fence is a method of the class that lies on subchannel 5 in the game's Direct3D, unless that has a method of this number with another meaning.
TEST_CASE(fence) {
    ChipGuest g(false);
    say(5, 0, {0x44}); say(5, 0x310, {77});
    run(g);
    CHECK_EQ(g.reg(0x400B10), 77u);
    say(5, 0, {0x9F}); say(5, 0x310, {78});
    run(g);
    CHECK_EQ(g.reg(0x400B10), 78u);
    CHECK_EQ(g.renderer.count(Asked::Finish), 2u);
    say(5, 0, {0x39}); say(5, 0x310, {79});
    run(g);
    CHECK_EQ(g.reg(0x400B10), 78u);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(unknown) {
    ChipGuest g(false);
    say(kBlits, 0, {0x9F}); say(kBlits, 0x1000, {1}); say(kBlits, 0x1000, {1});
    say(kSurfaces, 0, {0x62}); say(kSurfaces, 0x1000, {1});
    run(g);
    CHECK_EQ(g.machine.logged.size(), size_t(2));
    CHECK(g.machine.logged.size() == 2 && g.machine.logged[1].find("class 62 method 1000 is not known") != std::string::npos);
}

TEST_MAIN_BEGIN
    RUN(image_blits);
    RUN(clip_rectangle);
    RUN(blending);
    RUN(over_itself);
    RUN(where_the_renderer_has_drawn);
    RUN(rectangles);
    RUN(lines_of_bytes);
    RUN(fence);
    RUN(unknown);
TEST_MAIN_END
