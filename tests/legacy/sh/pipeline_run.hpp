// The tests of the guest with time, interrupts, devices and views of the memory (test_pipeline_sh2.cpp, test_pipeline_sh4.cpp), and of the one that has holes. HOLES_FILE: its .nshp.
#pragma once

#include "pipeline_first.hpp"

#include <memory>

// The port's own version of a function: the generated one is weak, and stays callable.
SH_FUNC(replaced) {
    ctx.r[4] += 1000u;
    replaced_original(ctx, base);
}

namespace {

// Interrupts of the machine: `handler` is the function of the guest that answers.
Interrupt interrupt(Guest& g, unsigned level, const char* handler) {
    const uint32_t address = g.at(handler), vector = 64 + level;
    if (kProfile == Profile::sh2) { g.ctx.vbr = kRam + kVectors; g.word(g.ctx.vbr + 4 * vector, address); }
    return {level, vector, address};
}
void numbers(Guest& g, uint32_t count) { for (uint32_t i = 0; i < count; ++i) g.word(kRam + kNumbers + 4 * i, i); }

TEST_CASE(time_is_exact) {
    Guest g;
    numbers(g, 100);
    for (uint32_t n : {1u, 5u, 100u}) {
        const uint64_t before = g.ctx.cycles;
        g.call("sum", kRam + kNumbers, n);
        CHECK_EQ(g.ctx.cycles - before, uint64_t(4 * n + 3));
    }
    uint64_t before = g.ctx.cycles;
    g.call("calls", 1);
    CHECK_EQ(g.ctx.cycles - before, uint64_t(11));
    before = g.ctx.cycles;
    g.call("bts", 0);                                              // the jump is taken
    CHECK_EQ(g.ctx.cycles - before, uint64_t(6));
    before = g.ctx.cycles;
    g.call("bts", 1);
    CHECK_EQ(g.ctx.cycles - before, uint64_t(7));
    before = g.ctx.cycles;
    g.call("inner_product", kRam + kNumbers, kRam + kNumbers, 10);
    CHECK_EQ(g.ctx.cycles - before, uint64_t(1 + 4 * 10 + 2));     // a product counts two
}

TEST_CASE(an_interrupt_in_a_loop) {
    Guest g;
    numbers(g, 200);
    unsigned raised = 0;
    Event line([&](uint64_t when) { g.host.lines.push_back(interrupt(g, 8, "handler")); if (++raised < 3) g.host.clock.at(line, when + 100); });
    g.host.clock.at(line, g.ctx.cycles + 50);
    CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 19900u);         // the loop did not notice
    CHECK_EQ(g.host.taken, 3u);
    CHECK_EQ(g.word(kRam + kCounter), 3u);
    CHECK_EQ(g.word(kRam + kWhere), g.at("sum") + 2);              // where it was: at the head of the loop
    CHECK_EQ(g.ctx.r[3] & ~(kSrT | kSrSeparate), 0u);              // the slot of `rte` saw the program's status register, and wrote the program's r3
    CHECK_EQ(ops::status::read_sr(g.ctx) & ~kSrT, 0u);
    // Masked, they wait.
    g.host.lines.push_back(interrupt(g, 8, "handler"));
    g.ctx.sr = 8u << 4;
    g.host.clock.attention();
    g.call("sum", kRam + kNumbers, 10);
    CHECK_EQ(g.host.taken, 3u);
    g.ctx.sr = 7u << 4;
    g.host.clock.attention();
    g.call("sum", kRam + kNumbers, 10);
    CHECK_EQ(g.host.taken, 4u);
}

TEST_CASE(the_slot_of_rte) {
    Guest g;
    numbers(g, 200);
    Event line([&](uint64_t) { g.host.lines.push_back(interrupt(g, 8, "late")); });
    g.host.clock.at(line, g.ctx.cycles + 50);
    g.ctx.r[2] = 0x5550;
    CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 19900u);         // the loop goes on where it was, whatever the slot did to the place that the address came from
    CHECK_EQ(g.host.taken, 1u);
    if (kProfile == Profile::sh4) CHECK_EQ(g.ctx.spc, 0x5550u);    // and the slot had the program's r2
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
    CHECK(g.word(kRam + kWhere) != g.at("sum") + 2);
    CHECK_EQ(ops::status::read_sr(g.ctx) & ~kSrT, 0u);
}

TEST_CASE(a_handler_that_goes_somewhere_else) {
    Guest g;
    numbers(g, 200);
    Event line([&](uint64_t) { g.host.lines.push_back(interrupt(g, 8, "deserter")); });
    g.host.clock.at(line, g.ctx.cycles + 50);
    CHECK_EQ(g.call("sum", kRam + kNumbers, 200), 77u);            // the loop was left for good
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
    for (const char* name : {"wait", "wait_for_flag"}) {           // through a pointer that only the caller knows, and at an address in the code
        g.word(flag, 0);
        g.host.checkpoints = 0;
        const uint64_t until = g.ctx.cycles + 100000;
        g.host.clock.at(sets, until);
        CHECK_EQ(g.call(name, flag), 5u);
        CHECK(g.ctx.cycles >= until && g.ctx.cycles < until + 100);
        CHECK(g.host.checkpoints < 10);                            // it did not look thirty thousand times
    }
    g.word(flag, 0);
    g.host.clock.at(sets, g.ctx.cycles + 5000);
    CHECK_EQ(g.call("wait_by_hand", flag, g.at("wait_by_hand") + 2), 5u);              // nobody could see that this is a loop, and the time passes in it all the same
    CHECK_EQ(g.host.calls_to_nowhere, 0u);
    // A register of a device changes with time alone: every turn is made.
    unsigned reads = 0;
    const uint64_t until = g.ctx.cycles + 6000;
    g.host.device_read = [&](uint32_t, unsigned) -> uint64_t { ++reads; return g.host.clock.now() >= until ? 7 : 0; };
    CHECK_EQ(g.call("wait", kProfile == Profile::sh4 ? 0xA05F8000u : 0x25F80004u), 7u);
    CHECK(reads >= 1999 && reads <= 2003);
}

TEST_CASE(other_views_of_the_code) {
    Guest g;
    CHECK_EQ(g.call("far_twice", 21), 42u);
    CHECK_EQ(g.call("past_the_cache"), 5u);
    CHECK_EQ(g.call("far_return"), 21u);
    g.call("call", 5, g.at("twice") + kUncached);
    CHECK_EQ(g.ctx.r[4], 10u);
    // A processor that comes back to a label, through the other view: nobody is inside the function.
    g.word(kRam + kNumbers, 30);
    g.ctx.r[0] = 1;
    g.ctx.r[4] = kRam + kNumbers;
    g.ctx.r[5] = 1;
    g.ctx.pr = kHostReturn;
    g.ctx.pc = g.at("sum") + 2 + kUncached;
    g.host.run(g.ctx, g.base(), kHostReturn);
    CHECK_EQ(g.ctx.r[0], 31u);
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

TEST_CASE(hooks_and_replacements) {
    Guest g;
    CHECK_EQ(g.call("hooked"), 1102u);                             // 1, the hook before the `nop`, the hook before the slot, and the slot
    CHECK_EQ(g.call("calls_replaced", 5), 1005u);
    g.ctx.pr = kHostReturn;
    g.ctx.r[4] = 5;
    g.ctx.pc = g.at("replaced");
    replaced_original(g.ctx, g.base());
    CHECK_EQ(g.ctx.r[0], 5u);
}

TEST_CASE(divisions_and_products) {
    Guest g;
    uint32_t state = 0x2545F491;
    const auto next = [&] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; };
    unsigned wrong = 0;
    for (int i = 0; i < 2000; ++i) {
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

TEST_CASE(what_was_not_translated) {
    PipelineMachine g(HOLES_FILE, holes_module, kRamBytes, kRam + kStack);
    g.call("runs_into_data", 0);
    CHECK_EQ(g.host.stopped_at, g.at("runs_into_data") + 4);       // two instructions ran, and it stops at the word that is none
    CHECK_EQ(g.ctx.r[0], 2u);
    CHECK(!g.host.stopped_why.empty());
    g.call("bad_slot");
    CHECK_EQ(g.host.stopped_at, g.at("bad_slot") + 2);
    CHECK_EQ(g.ctx.r[0], 2u);
    g.call("after_a_call");
    CHECK_EQ(g.host.stopped_at, g.at("after_a_call") + 6);
    CHECK_EQ(g.ctx.r[0], 3u);
    CHECK_EQ(g.call("leaves"), 3u);
}

}  // namespace

TEST_MAIN_BEGIN
RUN_FIRST_TESTS
RUN(time_is_exact);
RUN(an_interrupt_in_a_loop);
RUN(the_slot_of_rte);
RUN(an_interrupt_in_a_handler);
RUN(a_handler_that_goes_somewhere_else);
RUN(the_status_register_lets_them_in);
RUN(sleep_and_traps);
RUN(loops_that_wait);
RUN(other_views_of_the_code);
RUN(memories_inside_the_processor);
RUN(hooks_and_replacements);
RUN(divisions_and_products);
RUN(what_was_not_translated);
TEST_MAIN_END
