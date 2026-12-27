// What the guests of the pipeline tests (pipeline_guests.hpp) do when time passes and interrupts come, for a program that is interpreted, or in parts. The results are those that translated code has to give (pipeline_run.hpp), where
// it matters worked out by hand; only where an interrupt comes is finer: before any instruction, but never before one in a slot. `Guest` is the machine of the file that includes this.
#pragma once

#include "pipeline_first.hpp"

#include <set>

namespace {

Interrupt interrupt(Guest& g, unsigned level, const char* handler) {
    const uint32_t address = g.at(handler), vector = 64 + level;
    if (kProfile == Profile::sh2) { g.ctx.vbr = kRam + kVectors; g.word(g.ctx.vbr + 4 * vector, address); }
    return {level, vector, address};
}
void numbers(Guest& g, uint32_t count) { for (uint32_t i = 0; i < count; ++i) g.word(kRam + kNumbers + 4 * i, i); }

TEST_CASE(time_is_exact) {
    Guest g;
    numbers(g, 100);
    const auto cost = [&](const char* name, auto... arguments) { const uint64_t before = g.ctx.cycles; g.call(name, arguments...); return g.ctx.cycles - before; };
    for (uint32_t n : {1u, 5u, 100u}) CHECK_EQ(cost("sum", kRam + kNumbers, n), uint64_t(4 * n + 3));
    CHECK_EQ(cost("calls", 1), uint64_t(11));
    CHECK_EQ(cost("bts", 0), uint64_t(6));                         // the jump is taken
    CHECK_EQ(cost("bts", 1), uint64_t(7));
    CHECK_EQ(cost("inner_product", kRam + kNumbers, kRam + kNumbers, 10), uint64_t(1 + 4 * 10 + 2));                                       // a product counts two
}

// Interrupts all the time while a loop runs that notices none of them. sum(): mov ; loop: mov.l, dt, bf/s, add in the slot ; rts, nop.
TEST_CASE(interrupts_in_a_loop) {
    Guest g;
    numbers(g, 200);
    std::set<uint32_t> places;
    unsigned raised = 0;
    Event line([&](uint64_t when) {
        if (g.word(kRam + kWhere)) places.insert(g.word(kRam + kWhere));
        g.host.lines.push_back(interrupt(g, 8, "handler"));
        g.host.clock.at(line, when + 37 + 5 * (raised++ % 4));     // not always at the same place of the loop
    });
    g.host.clock.at(line, g.ctx.cycles + 50);
    CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 19900u);
    g.host.clock.cancel(line);
    CHECK(raised > 15 && g.host.taken + 1 >= raised);
    CHECK_EQ(g.word(kRam + kCounter), g.host.taken);
    const uint32_t sum = g.at("sum");
    for (uint32_t place : places) CHECK(place >= sum && place < sum + 14 && place != sum + 8 && place != sum + 12);                        // the two slots
    CHECK(everything_is_interpreted() ? places.size() > 1 : !places.empty());
    CHECK_EQ(ops::status::read_sr(g.ctx) & ~kSrT, 0u);
}

// So many of them that the host's stack would be full if each kept a frame.
TEST_CASE(many_interrupts) {
    Guest g;
    Event line([&](uint64_t when) { g.host.lines.push_back(interrupt(g, 8, "handler")); g.host.clock.at(line, when + 50); });
    g.host.clock.at(line, g.ctx.cycles + 50);
    CHECK_EQ(g.call("by_hand", 100000), 100000u);
    g.host.clock.cancel(line);
    CHECK(g.host.taken > 10000);
    CHECK_EQ(g.word(kRam + kCounter), g.host.taken);
    CHECK_EQ(g.ctx.r[15], kRam + kStack);
}

TEST_CASE(the_mask) {
    Guest g;
    numbers(g, 10);
    g.host.lines.push_back(interrupt(g, 8, "handler"));
    g.ctx.sr = 8u << 4;
    g.host.clock.attention();
    g.call("sum", kRam + kNumbers, 10);
    CHECK_EQ(g.host.taken, 0u);
    g.ctx.sr = 7u << 4;
    g.host.clock.attention();
    g.call("sum", kRam + kNumbers, 10);
    CHECK_EQ(g.host.taken, 1u);
}

TEST_CASE(an_interrupt_in_a_handler) {
    Guest g;
    numbers(g, 200);
    Event urgent([&](uint64_t) { g.host.lines.push_back(interrupt(g, 9, "handler")); });
    Event line([&](uint64_t when) { g.host.lines.push_back(interrupt(g, 3, "patient")); g.host.clock.at(urgent, when + 6); });
    g.host.clock.at(line, g.ctx.cycles + 50);
    CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 19900u);
    CHECK_EQ(g.host.taken, 2u);
    CHECK_EQ(g.word(kRam + kCounter), 1u);
    CHECK_EQ(g.word(kRam + kSeen), 1u);                            // it came while the first handler was at work
    CHECK_EQ(ops::status::read_sr(g.ctx) & ~kSrT, 0u);
}

TEST_CASE(handlers_that_go_somewhere_else) {
    {
        Guest g;
        numbers(g, 200);
        Event line([&](uint64_t) { g.host.lines.push_back(interrupt(g, 8, "deserter")); });
        g.host.clock.at(line, g.ctx.cycles + 50);
        CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 77u);        // the loop was left for good
    }
    Guest g;                                                       // the slot of `rte` changes the place that the address came from: too late
    numbers(g, 200);
    Event line([&](uint64_t) { g.host.lines.push_back(interrupt(g, 8, "late")); });
    g.host.clock.at(line, g.ctx.cycles + 50);
    g.ctx.r[2] = 0x5550;
    CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 19900u);
    CHECK_EQ(g.host.taken, 1u);
    if (kProfile == Profile::sh4) CHECK_EQ(g.ctx.spc, 0x5550u);
}

TEST_CASE(the_status_register_lets_them_in) {
    for (const char* name : {"critical", "open_here", "open_from_stack"}) {
        Guest g;
        g.ctx.sr = 15u << 4;
        g.host.lines.push_back(interrupt(g, 8, "handler"));
        g.host.clock.attention();
        g.call("passes");
        CHECK_EQ(g.host.taken, 0u);
        CHECK_EQ(g.call(name), 1u);                                // the counter, read right behind it
        CHECK_EQ(g.host.taken, 1u);
    }
}

TEST_CASE(sleep_and_traps) {
    Guest g;
    Event line([&](uint64_t) { g.host.lines.push_back(interrupt(g, 8, "handler")); });
    const struct { const char* name; uint32_t result; } naps[] = {{"nap", 2}, {"nap_in_slot", 3}, {"nap_and_return", 4}};
    unsigned count = 0;
    for (const auto& nap : naps) {
        const uint64_t until = g.ctx.cycles + 1000;
        g.host.clock.at(line, until);
        CHECK_EQ(g.call(nap.name), nap.result);
        ++count;
        CHECK_EQ(g.host.sleeps, count);
        CHECK_EQ(g.word(kRam + kCounter), count);
        CHECK(g.ctx.cycles >= until && g.ctx.cycles < until + 100);
    }
    g.ctx.vbr = kProfile == Profile::sh4 ? g.at("handler") - kVectorGeneral : kRam + kVectors;
    if (kProfile == Profile::sh2) g.word(g.ctx.vbr + 4 * 33, g.at("handler"));
    CHECK_EQ(g.call("trap"), 6u);
    CHECK_EQ(g.word(kRam + kCounter), count + 1);
    CHECK_EQ(g.word(kRam + kWhere), g.at("trap") + 4);
}

TEST_CASE(loops_that_wait) {
    Guest g;
    const uint32_t flag = kRam + kFlag;
    Event sets([&](uint64_t) { g.word(flag, 5); });
    for (const char* name : {"wait", "wait_for_flag", "wait_by_hand"}) {
        g.word(flag, 0);
        const uint64_t until = g.ctx.cycles + 5000;
        g.host.clock.at(sets, until);
        CHECK_EQ(g.call(name, flag, g.at("wait_by_hand") + 2), 5u);
        CHECK(g.ctx.cycles >= until && g.ctx.cycles < until + 100);
    }
    unsigned reads = 0;                                            // a register of a device, which changes with time alone
    const uint64_t until = g.ctx.cycles + 6000;
    g.host.device_read = [&](uint32_t, unsigned) -> uint64_t { ++reads; return g.host.clock.now() >= until ? 7 : 0; };
    CHECK_EQ(g.call("wait", kProfile == Profile::sh4 ? 0xA05F8000u : 0x25F80004u), 7u);
    CHECK(reads >= 1998 && reads <= 2003);
}

TEST_CASE(other_views_of_the_code) {
    Guest g;
    CHECK_EQ(g.call("far_twice", 21), 42u);
    CHECK_EQ(g.call("past_the_cache"), 5u);
    CHECK_EQ(g.call("far_return"), 21u);
    g.call("call", 5, g.at("twice") + kUncached);
    CHECK_EQ(g.ctx.r[4], 10u);
    CHECK_EQ(g.host.calls_to_nowhere, 0u);
}

TEST_CASE(memories_inside_the_processor) {
    Guest g;
    if (kProfile == Profile::sh2) {
        std::vector<uint8_t> cache(0x1000);
        g.ctx.scratch = cache.data();
        CHECK_EQ(g.call("cache_memory", 0x01234567), 0xFFFF8123u);
        CHECK_EQ(g.ctx.t, 0u);
        CHECK(cache[0x10] == 0x81 && cache[0x13] == 0x67);
        g.ctx.scratch = nullptr;
        return;
    }
    g.host.when_sent = [&] { g.host.lines.push_back(interrupt(g, 8, "handler")); g.host.clock.attention(); };
    CHECK_EQ(g.call("queue", 0x01020304), 1u);                     // the end of the transfer interrupts right behind the `pref`
    CHECK(g.host.sent.size() == 1 && g.host.sent[0] == 0xE0000000u);
    CHECK(g.ctx.sq[0] == 0x01020304u && g.ctx.sq[1] == 0x01020304u && g.ctx.sq[2] == 0);
    CHECK_EQ(g.word(kRam + kWhere), g.at("queue") + 8);
    g.host.when_sent = nullptr;
    g.call("queue_in_slot");
    CHECK(g.host.sent.size() == 2 && g.host.sent[1] == 0xE0000020u);
    g.call("caches", 0x8C001000u, 0x8C002000u);
    CHECK_EQ(g.host.cached.size(), size_t(3));
    if (g.host.cached.size() == 3) {
        CHECK(g.host.cached[0] == std::make_pair(0x8C001000u, CacheOp::invalidate));
        CHECK(g.host.cached[1] == std::make_pair(0x8C002000u, CacheOp::purge));
        CHECK(g.host.cached[2] == std::make_pair(0x8C001000u, CacheOp::write_back));
    }
}

TEST_CASE(divisions_and_products) {
    Guest g;
    uint32_t state = 0x2545F491;
    const auto next = [&] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; };
    unsigned wrong = 0;
    for (int i = 0; i < 500; ++i) {
        const uint32_t a = next(), b = (next() >> (1 + i % 31)) | 1;
        wrong += g.call("divide", a, b) != a / b;
    }
    CHECK_EQ(wrong, 0u);
    int64_t expected = 0;
    for (uint32_t i = 0; i < 20; ++i) {
        const uint32_t a = next(), b = next();
        g.word(kRam + kNumbers + 4 * i, a);
        g.word(kRam + kNumbers + 0x100 + 4 * i, b);
        expected = int64_t(uint64_t(expected) + uint64_t(int64_t(int32_t(a)) * int32_t(b)));
    }
    CHECK_EQ(g.call("inner_product", kRam + kNumbers, kRam + kNumbers + 0x100, 20), uint32_t(expected));
    CHECK_EQ(g.ctx.mach, uint32_t(uint64_t(expected) >> 32));
    static constexpr int16_t halves[] = {3, 5, -7, 100, 32767, -32768, -1, -1};
    for (uint32_t i = 0; i < 8; ++i) store_memory<SH_MEMORY, int16_t>(g.base(), kRam + kNumbers + 2 * i, halves[i]);
    CHECK_EQ(g.call("squares", kRam + kNumbers, 4), uint32_t(3 * 5 - 700 - 32767 * 32768 + 1));
    CHECK_EQ(g.ctx.mach, 0xFFFFFFFFu);
}

}  // namespace

#define RUN_SCENARIOS \
    RUN(time_is_exact); \
    RUN(interrupts_in_a_loop); \
    RUN(many_interrupts); \
    RUN(the_mask); \
    RUN(an_interrupt_in_a_handler); \
    RUN(handlers_that_go_somewhere_else); \
    RUN(the_status_register_lets_them_in); \
    RUN(sleep_and_traps); \
    RUN(loops_that_wait); \
    RUN(other_views_of_the_code); \
    RUN(memories_inside_the_processor); \
    RUN(divisions_and_products);
