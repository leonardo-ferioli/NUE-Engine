// The pushbuffer: every word that the pusher knows, a ring that wraps, what a wrong word does, and get while it runs. Each case with the FIFO on its thread and without.
#include "chip_guest.hpp"
#include "nue_test.h"

#include <chrono>
#include <thread>

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

static bool threaded = false;
static uint32_t cleared(ChipGuest& g) { const Call* c = g.renderer.last(Asked::Clear); return c ? c->value : ~0u; }

TEST_CASE(words) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kColorClearValue, 2), 0x11223344, 0xF0, methods(0, kFlipRead, 0)});
    CHECK(g.empty());
    CHECK_EQ(g.renderer.count(Asked::Clear), 1u);
    CHECK_EQ(cleared(g), 0xF0u);
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->get(kColorClearValue), 0x11223344u);
    CHECK_EQ(g.reg(0x40186C), 0x11223344u);
    // every parameter to the one method
    g.push({same_method(0, kClear, 3), 1, 2, 3});
    CHECK_EQ(g.renderer.count(Asked::Clear), 4u);
    CHECK_EQ(cleared(g), 3u);
    // the reference counter that a program reads from its channel
    g.push({methods(0, 0x50, 1), 0xCAFE});
    CHECK_EQ(g.reg(0x800048), 0xCAFEu);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(parameters_that_come_later) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kClear, 1)});
    CHECK_EQ(g.renderer.count(Asked::Clear), 0u);
    CHECK_EQ(g.reg(0x3228) >> 18 & 0x7FF, 1u);                      // the pusher waits in the middle of a method
    CHECK_EQ(g.reg(0x3228) & 0x1FFC, uint32_t(kClear));
    g.push({0x30});
    CHECK_EQ(cleared(g), 0x30u);
}

TEST_CASE(jumps) {
    ChipGuest g(threaded);
    g.start();
    const uint32_t far_away = 0x20000, block = 0x21000;
    g.push({methods(0, 0, 1), kHandle3d});
    // a state block that is called and returns
    g.ram32(block, methods(0, kClear, 1)); g.ram32(block + 4, 0xB); g.ram32(block + 8, 0x00020000);
    // both kinds of jump
    g.write({block | 2, methods(0, kClear, 1), 0xA, far_away | 1});
    const uint32_t back = g.put;
    g.ram32(far_away, methods(0, kClear, 1)); g.ram32(far_away + 4, 0xC); g.ram32(far_away + 8, 0x20000000 | back);
    g.push({methods(0, kClear, 1), 0xD});
    CHECK(g.empty());
    CHECK_EQ(g.renderer.count(Asked::Clear), 4u);
    if (g.renderer.count(Asked::Clear) == 4) {
        const uint32_t order[] = {0xB, 0xA, 0xC, 0xD};
        unsigned n = 0;
        for (const Call& c : g.renderer.calls) if (c.what == Asked::Clear) CHECK_EQ(c.value, order[n++]);
    }
    CHECK_EQ(g.reg(0x324C) & 1, 0u);
    CHECK_EQ(g.reg(0x2100), 0u);
}

TEST_CASE(ring) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d});
    uint32_t total = 0;
    for (unsigned round = 0; round < 3; ++round) {
        while (g.put + 16 < kRing + kRingBytes) { g.write({methods(0, kClear, 2), 0x10, 0}); ++total; if (total % 97 == 0) g.kick(); }
        g.kick();
        g.chip.finish();                                            // before the words at the start are written over
        g.write({kRing | 1});
        g.put = kRing;
        g.push({methods(0, kClear, 1), round});
        ++total;
        CHECK_EQ(cleared(g), round);
        CHECK(g.empty());
    }
    CHECK_EQ(g.renderer.count(Asked::Clear), total);
}

// What the console's own programs do after a pusher error: acknowledge, look, step over the word, go on.
static void step_over(ChipGuest& g) {
    CHECK(g.reg(0x100) & 0x100);
    CHECK_EQ(g.reg(0x2100), 0x1000u);
    CHECK_EQ(g.reg(0x3220) & 0x1011, 0x1011u);                      // access on, suspended, and still busy with it
    CHECK_EQ(g.reg(0x3214) & 0x10, 0x10u);
    g.reg(0x2100, 0x1000);
    CHECK(!g.machine.line(kIrqGfx));
    g.reg(0x3228, 0);
    if (g.reg(0x3240) != g.reg(0x3244)) g.reg(0x3244, g.reg(0x3244) + 4);
    g.reg(0x3220, g.reg(0x3220) & ~0x1000u);
    g.chip.finish();
}

TEST_CASE(errors) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d});
    // a word that is nothing
    uint32_t wrong = g.put;
    g.push({0x60000000, methods(0, kClear, 1), 1});
    CHECK(g.machine.line(kIrqGfx));
    CHECK_EQ(g.reg(0x3244), wrong);
    CHECK_EQ(g.reg(0x3228) >> 29, 4u);
    CHECK_EQ(g.renderer.count(Asked::Clear), 0u);
    step_over(g);
    CHECK_EQ(cleared(g), 1u);
    CHECK(g.empty());
    // a return from nowhere
    g.push({0x00020000, methods(0, kClear, 1), 2});
    CHECK_EQ(g.reg(0x3228) >> 29, 3u);
    step_over(g);
    CHECK_EQ(cleared(g), 2u);
    // a call inside a call: there is one place to return to
    const uint32_t block = 0x20000;
    g.ram32(block, block | 2); g.ram32(block + 4, 0x00020000);
    g.push({block | 2, methods(0, kClear, 1), 3});
    CHECK_EQ(g.reg(0x3228) >> 29, 1u);
    CHECK_EQ(g.reg(0x3244), block);
    CHECK_EQ(g.reg(0x324C) & 1, 1u);
    step_over(g);
    CHECK_EQ(cleared(g), 3u);
    CHECK(g.empty());
}

TEST_CASE(beyond_the_pushbuffer) {
    ChipGuest g(threaded);
    g.start();
    const uint32_t little = g.memory(0x101, kRing, 0xF);           // four words
    g.ram32(kRing, methods(0, 0, 1)); g.ram32(kRing + 4, kHandle3d); g.ram32(kRing + 8, methods(0, kClear, 5)); g.ram32(kRing + 12, 7);
    g.reg(0x322C, little >> 4);
    g.reg(0x800044, 0);                                             // offsets count from the memory object's base
    g.reg(0x800040, 0x20);
    g.chip.finish();
    CHECK_EQ(cleared(g), 7u);
    CHECK_EQ(g.reg(0x3228) >> 29, 6u);                              // protection
    CHECK_EQ(g.reg(0x800044), 0x10u);
    CHECK_EQ(g.reg(0x2100), 0x1000u);
}

TEST_CASE(get_moves) {
    ChipGuest g(threaded);
    g.start();
    std::vector<uint32_t> seen;
    g.renderer.hook = [&](const Call& c) { if (c.what == Asked::Clear) { seen.push_back(g.reg(0x800044)); seen.push_back(threaded ? g.reg(0x400700) : 1); } };
    g.write({methods(0, 0, 1), kHandle3d});
    const uint32_t first = g.put;
    g.push({methods(0, kClear, 1), 1, methods(0, kClear, 1), 2});
    CHECK_EQ(seen.size(), size_t(4));
    if (seen.size() != 4) return;
    CHECK_EQ(seen[0], first + 8);                                   // behind the word whose method runs, not at put
    CHECK_EQ(seen[2], first + 16);
    CHECK(seen[1] && seen[3]);                                      // the engine is busy with the last word although get has reached put
    CHECK(g.empty());
}

TEST_CASE(waiting_in_a_loop) {
    ChipGuest g(threaded);
    g.start();
    g.push({methods(0, 0, 1), kHandle3d});
    // A jump to itself, which the program patches when there is more. Put is somewhere behind it.
    const uint32_t loop = g.put;
    g.write({loop | 1, methods(0, kClear, 1), 9});
    g.kick();
    g.chip.finish();
    CHECK_EQ(g.reg(0x800044), loop);
    CHECK_EQ(g.renderer.count(Asked::Clear), 0u);
    g.ram32(loop, methods(0, kNop, 0));
    for (unsigned n = 0; n < 1000 && g.reg(0x800044) != g.put; ++n) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    g.chip.finish();
    CHECK_EQ(cleared(g), 9u);
}

TEST_CASE(objects) {
    ChipGuest g(threaded);
    g.start();
    // A handle that does not lie at the place it folds to is found all the same.
    g.object(0x3E, 1, {0x62});
    const uint32_t surfaces = 0x710000 + 8 * 0x3E;
    g.reg(0x710000 + 8 * 0x155, 0x0001F03E);
    g.reg(0x710000 + 8 * 0x155 + 4, g.reg(surfaces + 4));
    g.push({methods(0, 0, 1), kHandle3d, methods(3, 0, 1), 0x0001F03E, methods(3, 0x300, 1), 0xA});
    CHECK_EQ(g.reg(0x40014C) & 0xFF, 0x62u);
    CHECK_EQ(g.reg(0x400160 + 4 * 3) & 0xFF, 0x62u);
    CHECK_EQ(g.reg(0x3280) >> 12 & 3, 1u);
    CHECK(g.machine.logged.empty());
    // a handle that is not there, and the methods of nothing: said once, and the stream goes on
    g.push({methods(4, 0, 1), 0x777, methods(4, 0x300, 1), 1, methods(4, 0x300, 1), 1, methods(0, kClear, 1), 5});
    CHECK_EQ(cleared(g), 5u);
    CHECK_EQ(g.machine.logged.size(), size_t(2));
    // a memory object whose words change after it was bound
    const uint32_t color = g.memory(0x102, 0x40000, 0xFFFF);
    g.push({methods(0, kDmaColor, 1), 0x102, methods(0, kClear, 1), 6});
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->color.base, 0x40000u);
    g.reg(0x700000 + color + 8, 0x50003);
    g.reg(0x700000 + color + 4, 0x7FFF);
    g.push({methods(0, kClear, 1), 6});
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->color.base, 0x50000u);
    CHECK_EQ(g.renderer.last(Asked::Clear)->state->color.limit, 0x7FFFu);
}

TEST_MAIN_BEGIN
    for (const bool t : {false, true}) {
        threaded = t;
        std::printf("---- %s\n", t ? "on its thread" : "inside the store");
        RUN(words);
        RUN(parameters_that_come_later);
        RUN(jumps);
        RUN(ring);
        RUN(errors);
        RUN(beyond_the_pushbuffer);
        RUN(get_moves);
        RUN(waiting_in_a_loop);
        RUN(objects);
    }
TEST_MAIN_END
