// The register blocks: each one answers, each interrupt goes from its block through PMC to the line and is taken back by the block's own acknowledgement, time runs.
#include "chip_guest.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

constexpr uint64_t kSecond = 1000000000ull;

TEST_CASE(blocks) {
    ChipGuest g(false);
    CHECK_EQ(g.reg(0x000000), 0x02A000A2u);
    CHECK_EQ(g.reg(0x000100), 0u);
    // one register of each block that only remembers, whole and by its parts
    const uint32_t remembered[] = {0x001804, 0x00204C, 0x008910, 0x100240, 0x400B80, 0x600804, 0x680600, 0x712344, 0x7FFFFC};
    for (const uint32_t at : remembered) {
        g.reg(at, 0x12345678);
        CHECK_EQ(g.reg(at), 0x12345678u);
        CHECK_EQ(g.chip.read(at, 1), 0x78u);
        CHECK_EQ(g.chip.read(at + 1, 1), 0x56u);
        CHECK_EQ(g.chip.read(at + 2, 2), 0x1234u);
        g.chip.write(at + 1, 1, 0xAB);
        g.chip.write(at + 2, 2, 0xCDEF);
        CHECK_EQ(g.reg(at), 0xCDEFAB78u);
        CHECK_EQ(g.chip.read(at + 1, 2), 0xEFABu);
    }
    // the PCI configuration shows who this is, and keeps to it
    g.reg(0x001800, 0);
    CHECK_EQ(g.reg(0x001800), 0x02A010DEu);
    CHECK_EQ(g.reg(0x001808), 0x030000A1u);
    // memory: its size, and the flush that is over at once
    CHECK_EQ(g.reg(0x10020C), 1u << 20);
    CHECK_EQ(g.reg(0x100200) & 3, 3u);
    g.reg(0x100410, g.reg(0x100410) | 0x10000);
    CHECK_EQ(g.reg(0x100410) & 0x10000, 0u);
    // the clocks that the kernel has set, and that they have locked
    CHECK_EQ(g.reg(0x680500), 0x00011C01u);
    CHECK_EQ(g.reg(0x680514) & 0xE0000000, 0xE0000000u);
    CHECK_EQ(g.reg(0x680800), 479u);
    // caches that are always empty
    CHECK_EQ(g.reg(0x002400), 0x10u);
    CHECK_EQ(g.chip.read(0x003214, 1), 0x10u);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(unknown_registers) {
    ChipGuest g(false);
    for (unsigned n = 0; n < 3; ++n) { g.reg(0x400FF0, 77 + n); CHECK_EQ(g.reg(0x400FF0), 77 + n); }       // in a block: remembered
    CHECK_EQ(g.machine.logged.size(), size_t(2));                   // the store and the read, once each
    g.reg(0x300000, 5);                                             // in none
    CHECK_EQ(g.reg(0x300000), 0u);
    CHECK_EQ(g.machine.logged.size(), size_t(4));
    for (const uint32_t at : {0x007004u, 0x00A400u, 0x00B010u, 0x00D200u, 0x101000u}) { g.reg(at, at); CHECK_EQ(g.reg(at), at); }       // blocks with nothing to do
    CHECK_EQ(g.machine.logged.size(), size_t(4));
}

TEST_CASE(vga_registers) {
    ChipGuest g(false);
    g.chip.set_display(640, 480, 2560, 0x12);
    const auto crtc = [&](uint8_t index) { g.chip.write(0x6013D4, 1, index); return g.chip.read(0x6013D5, 1); };
    CHECK_EQ(crtc(0x01), 79u);                                      // 80 times 8 pixels
    CHECK_EQ(crtc(0x12), 479u & 0xFF);
    CHECK_EQ(crtc(0x13) | (crtc(0x19) & 0xE0) << 3, 2560u / 8);
    CHECK_EQ(crtc(0x28) & 3, 3u);
    g.chip.write(0x6013D4, 2, 0x571F);                              // index and data in one store
    CHECK_EQ(crtc(0x1F), 0x57u);
    CHECK_EQ(g.chip.read(0x6013D4, 2), 0x571Fu);
    // attributes: one port for index and data, and the status register sets it back to the index
    g.chip.read(0x6013DA, 1);
    g.chip.write(0x6013C0, 1, 5); g.chip.write(0x6013C0, 1, 0x3A);
    CHECK_EQ(g.chip.read(0x6013C1, 1), 0x3Au);
    // the palette: a ramp until somebody writes another one, three bytes per entry
    g.chip.write(0x6813C7, 1, 200);
    CHECK_EQ(g.chip.read(0x6813C9, 1), 200u);
    g.chip.write(0x6813C8, 1, 255);
    for (const uint32_t v : {1u, 2u, 3u, 4u}) g.chip.write(0x6813C9, 1, v);        // the fourth is entry 0 again
    g.chip.write(0x6813C7, 1, 255);
    CHECK_EQ(g.chip.read(0x6813C9, 1), 1u);
    CHECK_EQ(g.chip.read(0x6813C9, 1), 2u);
    CHECK_EQ(g.chip.read(0x6813C9, 1), 3u);
    CHECK_EQ(g.chip.read(0x6813C9, 1), 4u);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(interrupts) {
    ChipGuest g(false);
    // PCRTC, enabled in the block but not in PMC, then the other way round
    g.reg(0x600140, 1);
    g.machine.advance(kSecond / 60 + 1);
    CHECK_EQ(g.reg(0x600100), 1u);
    CHECK_EQ(g.reg(0x100), 0x01000000u);
    CHECK(!g.machine.line(kIrqGfx));
    g.reg(0x140, 1);
    CHECK(g.machine.line(kIrqGfx));
    g.reg(0x140, 0);                                                // what an interrupt routine does first
    CHECK(!g.machine.line(kIrqGfx));
    g.reg(0x140, 1);
    CHECK(g.machine.line(kIrqGfx));
    g.reg(0x100, 0xFFFFFFFF);                                       // PMC's status is made of the others: it cannot be taken back there
    CHECK_EQ(g.reg(0x100) & 0x7FFFFFFF, 0x01000000u);
    g.reg(0x600100, 0);
    CHECK(g.machine.line(kIrqGfx));
    g.reg(0x600100, 1);
    CHECK(!g.machine.line(kIrqGfx));
    // the software bit, which the store to PMC's status has set, has an enable bit of its own
    CHECK_EQ(g.reg(0x100), 0x80000000u);
    g.reg(0x140, 2);
    CHECK(g.machine.line(kIrqGfx));
    g.reg(0x100, 0);
    CHECK(!g.machine.line(kIrqGfx));
    g.reg(0x140, 1);
    g.reg(0x600140, 0);
    g.machine.advance(kSecond);
    CHECK_EQ(g.reg(0x600100), 1u);                                  // pending, but not enabled
    CHECK_EQ(g.reg(0x100), 0u);
}

TEST_CASE(timer) {
    ChipGuest g(false);
    g.reg(0x140, 1);
    // 233333324 Hz times 125 / 933: 31.26 MHz, 32 ns per tick, and the register counts 32 per tick, so it shows nanoseconds.
    g.reg(0x9200, 933);
    g.reg(0x9210, 125);
    g.reg(0x9410, 0);
    g.reg(0x9400, 0);
    CHECK_EQ(g.reg(0x9400), 0u);
    g.machine.advance(1000000);
    CHECK_NEAR(g.reg(0x9400), 1000000, 1000);
    CHECK_EQ(g.reg(0x9400) & 31, 0u);
    g.machine.advance(10 * kSecond);
    const uint64_t time = uint64_t(g.reg(0x9410)) << 32 | g.reg(0x9400);
    CHECK_NEAR(double(time), 10.001 * kSecond, 0.01 * kSecond);
    // a program sets it
    g.reg(0x9410, 7);
    g.reg(0x9400, 0x1000);
    CHECK_EQ(g.reg(0x9410), 7u);
    CHECK_EQ(g.reg(0x9400), 0x1000u);
    // the alarm comes when the low register gets there, not before, and once per round
    g.reg(0x9420, 0x1000 + 2000000);
    g.reg(0x9140, 1);
    g.machine.advance(1900000);
    CHECK(!g.machine.line(kIrqGfx));
    CHECK_EQ(g.reg(0x9100), 0u);
    g.machine.advance(200000);
    CHECK(g.machine.line(kIrqGfx));
    CHECK_EQ(g.reg(0x100), 0x00100000u);
    g.reg(0x9100, 1);
    CHECK(!g.machine.line(kIrqGfx));
    g.machine.advance(4 * kSecond);
    CHECK(!g.machine.line(kIrqGfx));
    g.machine.advance(kSecond / 2);                                 // 2^32 ns behind the first one
    CHECK(g.machine.line(kIrqGfx));
    // without its interrupt the status bit is there for who looks
    g.reg(0x9140, 0);
    g.reg(0x9100, 1);
    g.reg(0x9420, g.reg(0x9400) + 3200);
    CHECK_EQ(g.reg(0x9100), 0u);
    g.machine.advance(10000);
    CHECK_EQ(g.reg(0x9100), 1u);
    CHECK_EQ(g.reg(0x100), 0u);
    // twice the clock, twice the speed, and no jump
    const uint32_t before = g.reg(0x9400);
    g.reg(0x680500, 0x00003801 | 1u << 16 | 0);                     // multiplier 56 for 28
    CHECK_EQ(g.reg(0x9400), before);
    g.machine.advance(1000000);
    CHECK_NEAR(g.reg(0x9400) - before, 2000000, 2000);
}

TEST_CASE(register_window) {
    ChipGuest g(false);
    // vertex constants: the row in bits 4 up, w first; the index moves on
    g.reg(0x400750, 0x17 << 16 | 0x3C * 16);
    for (const float f : {4.0f, 3.0f, 2.0f, 1.0f}) g.reg(0x400754, bits(f));
    CHECK_EQ(g.reg(0x400750), 0x17u << 16 | (0x3C * 16 + 16));
    const uint32_t clear[] = {methods(0, kClear, 1), 1};
    g.chip.run(clear);
    const KelvinState& s = *g.renderer.last(Asked::Clear)->state;
    CHECK(s.constants[0x3C][0] == 1.0f && s.constants[0x3C][3] == 4.0f);
    g.reg(0x400750, 0x17 << 16 | 0x3C * 16);
    CHECK_EQ(g.reg(0x400754), bits(4.0f));
    CHECK_EQ(g.reg(0x400754), bits(3.0f));
    // the others are remembered
    g.reg(0x400750, 0xEA << 16 | 0x10);
    g.reg(0x400754, 0x1234);
    CHECK_EQ(g.reg(0x400754), 0u);
    g.reg(0x400750, 0xEA << 16 | 0x10);
    CHECK_EQ(g.reg(0x400754), 0x1234u);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(switched_off) {
    ChipGuest g(false);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kDepthFunction, 1), 0x203, methods(0, kNop, 1), 1});
    CHECK(g.machine.line(kIrqGfx));
    g.reg(0x200, 0xFFFFFFFF & ~0x1000u);
    g.reg(0x200, 0xFFFFFFFF);
    CHECK(!g.machine.line(kIrqGfx));
    CHECK_EQ(g.reg(0x400100), 0u);
    CHECK_EQ(g.reg(0x400720), 0u);
    const uint32_t clear[] = {methods(0, kClear, 1), 1};
    g.chip.run(clear);
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->get(kDepthFunction), 0u);
    CHECK_EQ(g.reg(0x3200), 1u);                                    // PFIFO was not touched
    g.reg(0x200, 0xFFFFFFFF & ~0x100u);
    CHECK_EQ(g.reg(0x3200), 0u);
}

TEST_CASE(other_channels) {
    ChipGuest g(false);
    g.start();
    g.reg(0x830040, 0x1230);                                        // channel 3 is not in the cache: its put goes to its record
    CHECK_EQ(g.reg(0x711000 + 3 * 0x40), 0x1230u);
    CHECK_EQ(g.reg(0x830040), 0x1230u);
    CHECK_EQ(g.reg(0x2508), 8u);
    CHECK_EQ(g.reg(0x800040), kRing);
}

TEST_MAIN_BEGIN
    RUN(blocks);
    RUN(unknown_registers);
    RUN(vga_registers);
    RUN(interrupts);
    RUN(timer);
    RUN(register_window);
    RUN(switched_off);
    RUN(other_channels);
TEST_MAIN_END
