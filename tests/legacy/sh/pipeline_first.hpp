// The tests that hold for a guest in any memory, with time and without: the first guest, delay slots, returns that go elsewhere. The file that includes this has included the guest's <name>.h and defined
//   PIPELINE_FILE       its .nshp
//   PIPELINE_MODULE     its CodeModule
//   PIPELINE_RAM        where its memory begins
#pragma once

#include "pipeline_machine.hpp"
#include "pipeline_memory.hpp"

using namespace nue::legacy::sh::test;
using nue::legacy::machine::Event;

namespace {

constexpr Profile kProfile = SH_PROFILE;
constexpr uint32_t kRam = PIPELINE_RAM;

struct Guest : PipelineMachine {
    Guest() : PipelineMachine(PIPELINE_FILE, PIPELINE_MODULE, kRamBytes, kRam + kStack) {}
};

TEST_CASE(the_words_are_the_ones_that_were_assembled_by_hand) {
    // All but the two literals, one of which is an address.
    static constexpr uint16_t words[] = {
        0xE000, 0x6146, 0x4510, 0x8FFC, 0x301C, 0x000B, 0x0009,                                                      // sum
        0x000B, 0x344C,                                                                                             // twice
        0x4F22, 0xD103, 0x410B, 0xE100, 0x6043, 0x301C, 0x4F26, 0x000B, 0x0009, 0, 0,                                 // calls
        0xE103, 0x3412, 0x890F, 0x6043, 0x4000, 0x6103, 0xC701, 0x001D, 0x0023, 0x0009, 0x0006, 0x000A, 0x000E,        // pick
        0x000B, 0xE00A, 0x000B, 0xE014, 0x000B, 0xE01E, 0x000B, 0xE0FF,
        0x8800, 0x8B00, 0xA001, 0x7401, 0x7410, 0x000B, 0x6043,                                                      // intoslot
        0xD001, 0x2F06, 0x000B, 0x4F26};                                                                            // latch
    Guest g;
    const uint32_t begin = g.program.sections[0].address;
    for (uint32_t i = 0; i < sizeof words / sizeof words[0]; ++i) {
        uint16_t word = 0;
        g.program.read_half(0, begin + 2 * i, &word);
        if (i != 18 && i != 19 && word != words[i]) { std::printf("  +%02X: %04X, and not %04X\n", unsigned(2 * i), unsigned(word), unsigned(words[i])); CHECK(word == words[i]); }
    }
    CHECK_EQ(g.word(begin + 0x24), begin + 0x0E);
    CHECK_EQ(g.word(begin + 0x68), 0x12345678u);
}

TEST_CASE(first_guest_runs) {
    Guest g;
    const uint32_t values[] = {1, 0x100, 0x12340000, 0xFFFFFFFF, 41}, p = kRam + kNumbers;
    for (uint32_t i = 0; i < 5; ++i) g.word(p + 4 * i, values[i]);
    CHECK_EQ(g.call("sum", p, 5), 0x12340129u);
    CHECK_EQ(g.ctx.r[4], p + 20);
    CHECK_EQ(g.ctx.r[5], 0u);
    CHECK_EQ(g.ctx.t, 1u);
    CHECK_EQ(g.call("calls", 7), 14u);
    const uint32_t picks[] = {10, 20, 30, 0xFFFFFFFF, 0xFFFFFFFF};
    for (uint32_t i = 0; i < 5; ++i) CHECK_EQ(g.call("pick", i), picks[i]);
    CHECK_EQ(g.call("pick", -1), 0xFFFFFFFFu);
    g.ctx.r[0] = 0;
    CHECK_EQ(g.call("intoslot", 100), 101u);
    g.ctx.r[0] = 5;
    CHECK_EQ(g.call("intoslot", 100), 117u);
    // latch() and calls() by hand: call_guest would put the registers back by itself.
    for (const char* name : {"latch", "calls"}) {
        g.ctx.pr = kHostReturn;
        g.ctx.pc = g.at(name);
        g.host.run(g.ctx, g.base(), kHostReturn);
        CHECK_EQ(g.ctx.r[15], kRam + kStack);
        if (name[0] == 'l') { CHECK_EQ(g.ctx.r[0], 0x12345678u); CHECK_EQ(g.ctx.pr, 0x12345678u); }
        else CHECK_EQ(g.ctx.pr, kHostReturn);
    }
}

TEST_CASE(slots) {
    Guest g;
    CHECK(g.call("bts", 0) == 1 && g.ctx.r[1] == 0);               // T is read before the slot, and the slot's T is what is left
    CHECK(g.call("bts", 5) == 2 && g.ctx.r[1] == 0);
    CHECK(g.call("bfs", 5) == 1 && g.ctx.r[1] == 1);
    CHECK(g.call("bfs", 0) == 2 && g.ctx.r[1] == 1);
    CHECK_EQ(g.call("bsr_slot"), 7u);
    CHECK_EQ(g.ctx.r[1], g.at("bsr_slot") + 6);                    // the slot of a call sees the new PR
    CHECK_EQ(g.call("jsr_slot"), 7u);
    CHECK_EQ(g.ctx.r[1], g.at("jsr_slot") + 8);
    CHECK(g.call("bsrf_slot") == 7 && g.ctx.r[1] == 0);
    CHECK(g.call("braf_slot") == 2 && g.ctx.r[1] == 0);
    CHECK(g.call("jmp_slot") == 7 && g.ctx.r[1] == 0);
    CHECK_EQ(g.call("jump_to", 0, g.at("leaf")), 7u);
    g.call("call", 5, g.at("twice"));
    CHECK_EQ(g.ctx.r[4], 10u);
    for (uint32_t i = 0; i < 3; ++i) CHECK_EQ(g.call("spread", 0, 4 * i), i + 1);
    CHECK_EQ(g.call("falls", 5), 6u);
    CHECK_EQ(g.call("early", 5), 8u);
    CHECK_EQ(g.host.calls_to_nowhere, 0u);
}

TEST_CASE(literals_in_slots) {
    if (kProfile != Profile::sh2) return;                          // the SH-4 refuses them: the test nue_test_legacy_sh_bad_slot
    Guest g;
    CHECK_EQ(g.call("literal_in_bra"), 0x11111111u);
    CHECK_EQ(g.call("address_in_bra"), g.at("address_in_bra") + 0x14);
    CHECK_EQ(g.call("literal_in_bts", 0), 0xFFFF8765u);            // the jump is taken: from where it goes
    CHECK_EQ(g.call("literal_in_bts", 1), 0x1234u);                // from the slot
    CHECK_EQ(g.call("literal_in_rts"), 0x33333333u);               // only the return address says where it is
}

TEST_CASE(returns_by_hand) {
    Guest g;
    CHECK_EQ(g.call("by_hand", 200000), 200000u);                  // if every one of them stayed on the host's stack it would be full
    CHECK_EQ(g.host.calls_to_nowhere, 0u);
}

TEST_CASE(returns_that_go_elsewhere) {
    Guest g;
    for (uint32_t i = 8; i < 14; ++i) g.ctx.r[i] = 100 + i;
    CHECK_EQ(g.call("escape", kRam + kBuffer, 5), 42u);
    for (uint32_t i = 8; i < 14; ++i) CHECK_EQ(g.ctx.r[i], 100 + i);
    CHECK_EQ(g.call("escape", kRam + kBuffer, 0), 42u);
    CHECK_EQ(g.call("through", 0, g.at("leaf")), 8u);
    CHECK_EQ(g.call("through", 0, g.at("skip")), 100u);            // nothing is added: the return address of the level between was dropped
}

TEST_CASE(tasks_on_two_stacks) {
    Guest g;
    const uint32_t two = kRam + kTaskTwo;
    g.word(kRam + kWord, 0);
    g.word(two, kRam + kSecondStack - 4);                          // as if it had given the processor away once already: at the beginning of its loop
    g.word(two + 4, g.at("task") + 6);
    g.word(two + 8, two);
    g.word(two + 12, 3);
    g.word(kRam + kSecondStack - 4, 0x5550);
    g.ctx.r[8] = kRam + kTaskOne;
    g.call<void>("task");
    CHECK_EQ(g.word(kRam + kWord), 121212u);
    CHECK_EQ(g.ctx.r[8], kRam + kTaskOne);
}

}  // namespace

#define RUN_FIRST_TESTS \
    RUN(the_words_are_the_ones_that_were_assembled_by_hand); \
    RUN(first_guest_runs); \
    RUN(slots); \
    RUN(literals_in_slots); \
    RUN(returns_by_hand); \
    RUN(returns_that_go_elsewhere); \
    RUN(tasks_on_two_stacks);
