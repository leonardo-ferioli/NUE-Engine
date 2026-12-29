// What stops the FIFO and what lets it go on: its access bits, a software interrupt, a flip, a change of context; and words that need no FIFO at all.
#include "chip_guest.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

static bool threaded = false;

TEST_CASE(access_bits) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d});
    const struct { uint32_t offset, off, on; } stops[] = {{0x400720, 0, 1}, {0x3250, 0, 1}, {0x3200, 0, 1}, {0x3220, 0, 1}, {0x3204, 0, 0x100}};
    unsigned done = 0;
    for (const auto& s : stops) {
        g.reg(s.offset, s.off);
        g.push({methods(0, kClear, 1), done});
        CHECK_EQ(g.renderer.count(Asked::Clear), done);
        CHECK_EQ(g.reg(0x3220) & 0x10, 0u);                         // not busy: a program polls this after it has taken the access away
        CHECK_EQ(g.reg(0x400700), 0u);
        CHECK(g.reg(0x800044) != g.put);
        g.reg(s.offset, s.on);
        g.chip.finish();
        CHECK_EQ(g.renderer.count(Asked::Clear), ++done);
        CHECK(g.empty());
    }
    // the bit of the channel in the mode register does the same as the one of the push register
    g.reg(0x3204, 0);
    g.push({methods(0, kClear, 1), 1});
    CHECK_EQ(g.renderer.count(Asked::Clear), done);
    g.reg(0x2504, 1);
    g.chip.finish();
    CHECK_EQ(g.renderer.count(Asked::Clear), done + 1);
}

// After the store that takes the access away nothing more is executed, however much there is to do.
TEST_CASE(stops_at_once) {
    ChipGuest g(threaded);
    g.start();
    g.write({methods(0, 0, 1), kHandle3d});
    for (unsigned n = 0; n < 2000; ++n) g.write({methods(0, kClear, 1), n});
    if (!threaded) g.reg(0x400720, 0);
    g.kick();
    g.reg(0x400720, 0);
    while (g.reg(0x400700)) {}
    const uint32_t get = g.reg(0x800044);
    const unsigned done = g.renderer.count(Asked::Clear);
    for (unsigned n = 0; n < 1000; ++n) CHECK_EQ(g.reg(0x800044), get);
    CHECK_EQ(g.renderer.count(Asked::Clear), done);
    g.reg(0x400720, 1);
    g.chip.finish();
    CHECK_EQ(g.renderer.count(Asked::Clear), 2000u);
    for (unsigned n = 0; n < g.renderer.calls.size(); ++n) if (g.renderer.calls[n].value != n) { CHECK_EQ(g.renderer.calls[n].value, n); break; }
}

TEST_CASE(software_interrupt) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kNop, 1), 0, methods(0, kClear, 1), 1});
    CHECK(!g.machine.line(kIrqGfx));                                // without a parameter it is nothing
    g.push({methods(0, kNop, 1), 0xFAB, methods(0, kClear, 1), 2});
    CHECK(g.machine.line(kIrqGfx));
    CHECK_EQ(g.reg(0x100), 0x1000u);
    CHECK_EQ(g.reg(0x400100), 0x00100000u);
    CHECK_EQ(g.reg(0x400108), 1u);
    CHECK_EQ(g.reg(0x400704), uint32_t(kNop));                      // channel 0, subchannel 0
    CHECK_EQ(g.reg(0x400708), 0xFABu);
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    CHECK_EQ(g.reg(0x800044), g.put - 8);                           // stands behind the word that asked
    CHECK_EQ(g.reg(0x400700), 0u);
    // another bit, or taking the access away and giving it back, does not end it
    g.reg(0x400100, 0x1001);
    g.reg(0x400720, 0);
    g.reg(0x400720, 1);
    g.chip.finish();
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    g.reg(0x400100, 0x00100000);
    g.chip.finish();
    CHECK(!g.machine.line(kIrqGfx));
    CHECK_EQ(g.renderer.count(Asked::Clear), 2u);
    CHECK(g.empty());
    // the same from a class of the 2D engine, on its own subchannel
    g.object(kHandle2d + 0x62, 1, {0x62});
    g.push({methods(4, 0, 1), kHandle2d + 0x62, methods(4, 0x100, 1), 7});
    CHECK_EQ(g.reg(0x400704), 0x00040100u);
    CHECK_EQ(g.reg(0x400708), 7u);
}

TEST_CASE(flip) {
    ChipGuest g(threaded);
    g.start();
    // Three buffers: read 0, write 1. The program that wants a third one has to wait until the display has taken one.
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kFlipRead, 3), 0, 1, 3, methods(0, kFlipIncrement, 1), 0, methods(0, kFlipStall, 1), 0, methods(0, kClear, 1), 1});
    CHECK_EQ(g.reg(0x400710) & 0x77700000, 0x30200000u);
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    g.push({methods(0, kFlipIncrement, 1), 0, methods(0, kFlipStall, 1), 0, methods(0, kClear, 1), 2});
    CHECK_EQ(g.reg(0x400710) & 0x77700000, 0x30000000u);            // the write counter has gone round and met the other
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    CHECK_EQ(g.reg(0x400700), 0u);
    g.reg(0x40071C, 1);                                             // not the read counter's bit
    g.chip.finish();
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    g.reg(0x40071C, 2);
    g.chip.finish();
    CHECK_EQ(g.reg(0x400710) & 0x77700000, 0x31000000u);
    CHECK_EQ(g.renderer.count(Asked::Clear), 2u);
    CHECK(g.empty());
}

TEST_CASE(context_switch) {
    ChipGuest g(threaded);
    g.start(false);
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kClear, 1), 1});
    CHECK(g.machine.line(kIrqGfx));
    CHECK_EQ(g.reg(0x400100), 0x1000u);
    CHECK_EQ(g.reg(0x400704) >> 20 & 0x1F, 0u);
    CHECK_EQ(g.renderer.count(Asked::Clear), 0u);
    // the routine of a program: access off, acknowledge, load the context, say whose it is, access on
    g.reg(0x400720, 0);
    g.reg(0x400100, 0x1000);
    g.chip.finish();                                                // a program looks at the next register until it says so
    CHECK_EQ(g.reg(0x400700), 0u);
    const uint32_t context = 0x20000;
    g.reg(0x700000 + context, 1);                                   // a 3D object
    g.reg(0x700000 + context + 0x231C + 16 * 5, bits(4.0f));        // constant 5, backwards
    g.reg(0x700000 + context + 0x231C + 16 * 5 + 12, bits(1.0f));
    g.reg(0x700000 + context + 0x1A9C + 16 * 2, 0xD0D0);            // the last word of slot 2
    g.reg(0x400784, context >> 4);
    g.reg(0x400788, 1);
    g.reg(0x400148, 1);
    g.reg(0x400144, 0x10010100);
    CHECK_EQ(g.renderer.count(Asked::Clear), 0u);
    g.reg(0x400720, 1);
    g.chip.finish();
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    if (!g.renderer.last(Asked::Clear)) return;
    const KelvinState& s = *g.renderer.last(Asked::Clear)->state;
    CHECK(s.constants[5][3] == 4.0f && s.constants[5][0] == 1.0f);
    CHECK_EQ(s.program[2][3], 0xD0D0u);
    // it is asked once: another object of the same channel is bound without
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kClear, 1), 2});
    CHECK_EQ(g.renderer.count(Asked::Clear), 2u);
    CHECK(!g.machine.line(kIrqGfx));
    // and written back somewhere else
    g.push({methods(0, kConstantLoad, 1), 7, methods(0, kConstantData, 4), bits(1), bits(2), bits(3), bits(4)});
    g.reg(0x400784, 0x30000 >> 4);
    g.reg(0x400788, 2);
    CHECK_EQ(g.reg(0x730000) & 1, 1u);
    CHECK_EQ(g.reg(0x730000 + 0x231C + 16 * 7), bits(4.0f));
    CHECK_EQ(g.reg(0x730000 + 0x231C + 16 * 7 + 12), bits(1.0f));
    CHECK_EQ(g.reg(0x730000 + 0x1A9C + 16 * 2), 0xD0D0u);
}

// The same words with a thread and without give the same calls, in the same order.
TEST_CASE(both_ways) {
    std::vector<uint32_t> asked[2];
    for (const bool t : {false, true}) {
        ChipGuest g(t);
        g.start();
        g.write({methods(0, 0, 1), kHandle3d, methods(0, kDmaColor, 2), kHandleRam, kHandleRam, methods(0, kSurfaceFormat, 2), 0x128, 0x01000100, methods(0, kClipX, 2), 64 << 16, 64 << 16});
        for (unsigned n = 0; n < 300; ++n) {
            g.write({methods(0, kColorOffset, 1), (n & 3) * 0x4000 + 0x40000, methods(0, kClear, 1), 0xF0 + n, methods(0, kBeginEnd, 1), 5, same_method(0, kElements16, 3), n, n + 1, n + 2,
                     methods(0, kBeginEnd, 1), 0});
            if (n % 7 == 0) g.kick();
        }
        g.kick();
        g.chip.finish();
        for (const Call& c : g.renderer.calls) {
            asked[t].push_back(uint32_t(c.what));
            asked[t].push_back(c.value);
            asked[t].push_back(c.state ? c.state->get(kColorOffset) : 0);
            for (const uint32_t i : c.batch.indices) asked[t].push_back(i);
        }
    }
    CHECK_EQ(asked[0].size(), size_t(300 * 2 * 3 + 300 * 6));
    CHECK(asked[0] == asked[1]);
}

TEST_CASE(without_a_pushbuffer) {
    ChipGuest g(threaded);
    // no table of handles, no context, nothing enabled: the words alone. Neither a software interrupt nor a flip stops them.
    const uint32_t words[] = {methods(0, kDmaColor, 1), 1, methods(0, kNop, 1), 5, methods(0, kFlipStall, 1), 0, methods(0, kClear, 1), 3, methods(2, 0, 1), 0x62, methods(2, 0x300, 1), 4};
    g.chip.run(words);
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    if (!g.renderer.last(Asked::Clear)) return;
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->color.base, 0u);
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->color.limit, (1u << 20) - 1);
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->vertex_a.limit, (1u << 20) - 1);
    CHECK_EQ(g.reg(0x400708), 5u);
    CHECK(g.machine.logged.empty());
}

TEST_MAIN_BEGIN
    for (const bool t : {false, true}) {
        threaded = t;
        std::printf("---- %s\n", t ? "on its thread" : "inside the store");
        RUN(access_bits);
        RUN(stops_at_once);
        RUN(software_interrupt);
        RUN(flip);
        RUN(context_switch);
        RUN(without_a_pushbuffer);
    }
    RUN(both_ways);
TEST_MAIN_END
