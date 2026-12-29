// The display side: vertical blanks in the console's time, the raster line, and which picture goes to the renderer when.
#include "chip_guest.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

constexpr uint64_t kSecond = 1000000000ull, kBlank = kSecond / 60 + 1, kInBlank = kSecond / 60 * 46 / 525;       // from blank to blank; a little more than one lasts

TEST_CASE(sixty_blanks) {
    ChipGuest g(false);
    g.reg(0x140, 1);
    g.reg(0x600140, 1);
    unsigned blanks = 0;
    for (unsigned ms = 0; ms < 1000; ++ms) {
        g.machine.advance(1000000);
        if (!g.machine.line(kIrqGfx)) continue;
        ++blanks;
        g.reg(0x600100, 1);
        CHECK(!g.machine.line(kIrqGfx));
    }
    CHECK_EQ(blanks, 60u);
    CHECK_EQ(g.machine.raised(kIrqGfx), 60u);
    g.chip.set_refresh(50);                                         // the other half of the world
    blanks = 0;
    for (unsigned ms = 0; ms < 1000; ++ms) { g.machine.advance(1000000); if (g.reg(0x600100) & 1) { ++blanks; g.reg(0x600100, 1); } }
    CHECK_EQ(blanks, 50u);
}

TEST_CASE(raster_line) {
    ChipGuest g(false);
    g.chip.set_display(640, 480, 2560, 0x12);
    g.reg(0x600100, 1);
    while (!(g.reg(0x600100) & 1)) g.machine.advance(100000);
    // the blank begins when the picture is over
    const uint32_t first = g.reg(0x600808);
    CHECK(first >= 480 && first < 485);
    CHECK_EQ(g.chip.read(0x6013DA, 1) & 8, 8u);
    // through the 45 lines of the blank to line 0, and then down the picture
    g.machine.advance(kSecond / 60 * 45 / 525);
    CHECK(g.reg(0x600808) < 5);
    CHECK_EQ(g.chip.read(0x6013DA, 1) & 8, 0u);
    uint32_t before = g.reg(0x600808);
    for (unsigned n = 0; n < 10; ++n) {
        g.machine.advance(kSecond / 60 * 40 / 525);
        const uint32_t now = g.reg(0x600808);
        CHECK(now > before && now - before >= 39 && now - before <= 41);
        before = now;
    }
}

// The way of the game's Direct3D: a routine at every blank stores the address of the buffer that is ready and counts the flip.
TEST_CASE(flips) {
    ChipGuest g(false);
    g.chip.set_display(640, 480, 2560, 0x1E);
    g.reg(0x400710, 0x30000000);
    g.reg(0x600800, 0x80040000);                                    // the kernel, at the mode's start; the address without the processor's window
    CHECK_EQ(g.renderer.count(Asked::Present), 1u);
    CHECK_EQ(g.reg(0x600800), 0x00040000u);
    for (unsigned n = 0; n < 6; ++n) {
        g.machine.advance(kBlank);
        g.reg(0x600100, 1);
        const uint32_t buffer = 0x40000 + 0x10000 * (n % 3 + 1);
        g.reg(0x600800, buffer);
        g.reg(0x40071C, 2);
        CHECK_EQ(g.renderer.count(Asked::Present), n + 2);          // at the store, once
        const Picture& p = g.renderer.last(Asked::Present)->picture;
        CHECK_EQ(p.address, buffer);
        CHECK(p.width == 640 && p.height == 480 && p.pitch == 2560 && p.format == 0x1E && !p.overlay.on);
    }
    // three stores between two blanks: the first is shown, then the last
    g.machine.advance(kBlank);
    const unsigned shown = g.renderer.count(Asked::Present);
    g.reg(0x600800, 0x41000); g.reg(0x600800, 0x42000); g.reg(0x600800, 0x43000);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 1);
    CHECK_EQ(g.renderer.last(Asked::Present)->picture.address, 0x41000u);
    g.machine.advance(kBlank);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 1);          // the blank is the program's: it may store another one
    g.machine.advance(kInBlank);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 2);
    CHECK_EQ(g.renderer.last(Asked::Present)->picture.address, 0x43000u);
    g.machine.advance(kBlank);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 2);          // nothing new
    // a flip without another address: the same buffer, drawn again
    g.reg(0x40071C, 2);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 2);
    g.machine.advance(kBlank);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 3);
}

// One picture waits, and the routine of the next blank has a newer one: that is seen at once, and the program does not run one blank behind from then on. The same behind a pause.
TEST_CASE(flip_in_the_blank) {
    ChipGuest g(false);
    g.chip.set_display(640, 480, 2560, 0x12);
    g.reg(0x600800, 0x40000);
    g.reg(0x600800, 0x41000);
    for (unsigned n = 0; n < 3; ++n) {
        const unsigned shown = g.renderer.count(Asked::Present);
        g.machine.advance(kBlank);
        CHECK_EQ(g.renderer.count(Asked::Present), shown);
        g.reg(0x600800, 0x50000 + 0x1000 * n);
        g.reg(0x40071C, 2);
        CHECK_EQ(g.renderer.count(Asked::Present), shown + 1);
        CHECK_EQ(g.renderer.last(Asked::Present)->picture.address, 0x50000 + 0x1000 * n);
    }
    const unsigned shown = g.renderer.count(Asked::Present);
    g.machine.advance(8 * kBlank + kInBlank);                       // long enough for the picture to be shown without a reason
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 2);
    g.reg(0x40071C, 2);                                             // drawn again behind it, at the same address
    g.machine.advance(kBlank);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 3);
    g.machine.advance(kBlank);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 3);
}

// A program that draws into the buffer on the display and flips nothing is seen too; an output that is switched off is not.
TEST_CASE(no_flips) {
    ChipGuest g(false);
    g.machine.advance(kSecond);
    CHECK_EQ(g.renderer.count(Asked::Present), 0u);                 // no mode yet
    g.chip.set_display(640, 480, 2560, 0x12);
    g.machine.advance(kSecond);
    const unsigned shown = g.renderer.count(Asked::Present);
    CHECK(shown > 50 && shown <= 60);
    g.chip.set_display(0, 0, 0, 0x12);
    g.machine.advance(kSecond);
    CHECK_EQ(g.renderer.count(Asked::Present), shown);
}

TEST_CASE(overlay) {
    ChipGuest g(false);
    g.reg(0x140, 1);
    g.reg(0x8140, 0x11);
    g.chip.set_display(640, 480, 2560, 0x12);
    g.reg(0x600800, 0x40000);
    const auto fill = [&](uint32_t buffer, uint32_t offset) {
        const uint32_t n = 4 * buffer;
        g.reg(0x8900 + n, 0); g.reg(0x8908 + n, 0x07FFFFFF); g.reg(0x8910 + n, 0x1000); g.reg(0x8918 + n, 0x1000);
        g.reg(0x8920 + n, offset); g.reg(0x8928 + n, 240 << 16 | 320); g.reg(0x8930 + n, 32 << 16 | 16 * 2 + 8);
        g.reg(0x8938 + n, 0x80000); g.reg(0x8940 + n, 0x100000); g.reg(0x8948 + n, 100 << 16 | 50); g.reg(0x8950 + n, 200 << 16 | 600);
        g.reg(0x8958 + n, 640 | 1 << 16 | 1 << 20);
    };
    g.reg(0x8B00, 0x00FF00FF);
    g.machine.advance(kBlank);
    g.reg(0x8704, 0);
    fill(0, 0x60000);
    const unsigned shown = g.renderer.count(Asked::Present);
    g.reg(0x8700, 1);
    CHECK_EQ(g.renderer.count(Asked::Present), shown + 1);
    const Picture::Overlay o = g.renderer.last(Asked::Present)->picture.overlay;
    CHECK(o.on && o.color_key && !o.uyvy);                          // the order Y U Y V
    CHECK_EQ(o.key, 0x00FF00FFu);
    CHECK_EQ(o.address, 0x60000u);
    CHECK_EQ(o.pitch, 640u);
    CHECK(o.x == 50 && o.y == 100 && o.width == 600 && o.height == 200);
    CHECK(o.from_x == 2.5f && o.from_y == 2.0f && o.step_x == 0.5f && o.step_y == 1.0f);
    CHECK_EQ(g.reg(0x8700), 1u);
    // the second buffer takes over; the first is free, and says so, at the next blank
    fill(1, 0x70000);
    g.reg(0x895C, 640);
    g.machine.advance(kBlank);
    g.reg(0x8700, 0x11);
    CHECK_EQ(g.renderer.last(Asked::Present)->picture.overlay.address, 0x70000u);
    CHECK(g.renderer.last(Asked::Present)->picture.overlay.uyvy && !g.renderer.last(Asked::Present)->picture.overlay.color_key);
    CHECK_EQ(g.reg(0x8700), 0x11u);
    CHECK_EQ(g.reg(0x8100), 0u);
    g.machine.advance(kBlank);
    CHECK_EQ(g.reg(0x8700), 0x10u);
    CHECK_EQ(g.reg(0x8100), 1u);
    CHECK_EQ(g.reg(0x100), 0x00010000u);
    CHECK(g.machine.line(kIrqGfx));
    g.reg(0x8100, 1);
    CHECK(!g.machine.line(kIrqGfx));
    // stopped
    g.reg(0x8704, 1);
    CHECK_EQ(g.reg(0x8700), 0u);
    CHECK(!g.renderer.last(Asked::Present)->picture.overlay.on);
    CHECK(g.machine.logged.empty());
}

// With a thread the pictures go to the renderer there, in the place that they have among the methods; when it is late, only the newest.
TEST_CASE(on_the_thread) {
    ChipGuest g(true);
    g.start();
    g.chip.set_display(640, 480, 2560, 0x12);
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kClear, 1), 1});
    g.reg(0x600800, 0x40000);
    g.chip.finish();
    CHECK_EQ(g.renderer.calls.size(), size_t(2));
    CHECK_EQ(g.renderer.last(Asked::Present)->picture.address, 0x40000u);
    g.reg(0x400720, 0);                                             // stopped, and it shows pictures all the same
    g.machine.advance(kBlank);
    g.reg(0x600800, 0x50000);
    g.chip.finish();
    CHECK_EQ(g.renderer.count(Asked::Present), 2u);
}

TEST_MAIN_BEGIN
    RUN(sixty_blanks);
    RUN(raster_line);
    RUN(flips);
    RUN(flip_in_the_blank);
    RUN(no_flips);
    RUN(overlay);
    RUN(on_the_thread);
TEST_MAIN_END
