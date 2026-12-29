// TMU. The expected counts come from a counter of the test's own that takes one step at a time, as the hardware does.
#include "onchip_support.hpp"

using namespace nue::legacy::dreamcast;
using namespace nue::legacy::dreamcast::test;

namespace {

constexpr uint32_t kPeriods[5] = {16, 64, 256, 1024, 4096};        // processor cycles for each count: 200 MHz against 50 MHz divided by 4, 16, 64, 256, 1024

constexpr uint32_t of(uint32_t reg, unsigned timer) { return reg + timer * 0xC; }

// Down by one; behind 0 comes the value to begin again with, and the flag goes up.
struct Steps {
    uint32_t count, again;
    unsigned through = 0;
    void go(uint64_t steps) {
        while (steps--) {
            if (count) { --count; continue; }
            count = again;
            ++through;
        }
    }
};

}  // namespace

TEST_CASE(every_clock_counts_at_its_own_pace) {
    for (unsigned clock = 0; clock < 5; ++clock) for (unsigned timer = 0; timer < 3; ++timer) {
        Rig c;
        const uint64_t each = kPeriods[clock], started = 777;      // in the middle of a count: the divider runs always, and the first count comes when it does
        c.spend(started);
        c.set16(of(TCR, timer), clock);
        c.set32(of(TCNT, timer), 1000000);
        c.set8(TSTR, 1u << timer);
        CHECK_EQ(c.get32(of(TCNT, timer)), 1000000u);
        for (uint64_t cycles : {uint64_t(1), uint64_t(15), uint64_t(16), each - 1, each, 3 * each + 5, 999 * each, uint64_t(12345)}) {
            c.spend(cycles);
            CHECK_EQ(c.get32(of(TCNT, timer)), uint32_t(1000000 - (c.now() / each - started / each)));
        }
        CHECK_EQ(c.get16(of(TCR, timer)), clock);                  // it was never through
        for (unsigned other = 0; other < 3; ++other) if (other != timer) CHECK_EQ(c.get32(of(TCNT, other)), 0xFFFFFFFFu);
        CHECK(c.nothing_armed());
    }
}

TEST_CASE(through_zero_again_and_again) {
    Rig c;
    Steps model{4, 9};
    c.set32(TCOR, 9);
    c.set32(TCNT, 4);
    c.set8(TSTR, 1);
    for (unsigned i = 0; i < 40; ++i) {
        CHECK_EQ(c.get32(TCNT), model.count);
        CHECK_EQ(c.get16(TCR) >> 8 & 1, model.through ? 1u : 0u);
        c.spend(16);
        model.go(1);
    }
    CHECK_EQ(model.through, 4u);
    // The same when nobody looks for a long time.
    for (uint64_t steps : {uint64_t(1), uint64_t(9), uint64_t(10), uint64_t(11), uint64_t(100003)}) {
        c.spend(16 * steps);
        model.go(steps);
        CHECK_EQ(c.get32(TCNT), model.count);
    }
    // One count for each period: TCOR 0.
    c.set32(TCOR, 0);
    c.spend(16 * 25);
    CHECK_EQ(c.get32(TCNT), 0u);
    // The longest round there is, 2^32 counts.
    c.set32(TCOR, 0xFFFFFFFF);
    c.set32(TCNT, 0);
    c.spend(16);
    CHECK_EQ(c.get32(TCNT), 0xFFFFFFFFu);
    c.spend(uint64_t(16) << 32);
    CHECK_EQ(c.get32(TCNT), 0xFFFFFFFFu);
}

TEST_CASE(the_flag) {
    Rig c;
    c.set32(TCOR, 99);
    c.set32(TCNT, 0);
    c.set16(TCR, 0x100);                                           // cannot be set by writing it
    CHECK_EQ(c.get16(TCR), 0u);
    c.set8(TSTR, 1);
    c.spend(16);
    CHECK_EQ(c.get16(TCR), 0x100u);
    CHECK(!c.up(kTimer0));                                         // it asks for no interrupt
    c.set16(TCR, 0x100);                                           // stays: only 0 clears it
    CHECK_EQ(c.get16(TCR), 0x100u);
    c.set16(TCR, 0);
    CHECK_EQ(c.get16(TCR), 0u);
    c.spend(16 * 99);
    CHECK_EQ(c.get16(TCR), 0u);
    c.spend(16);
    CHECK_EQ(c.get16(TCR), 0x100u);
}

TEST_CASE(an_interrupt_at_its_time) {
    Rig c;
    c.set16(IPRA, 0x0C70);                                         // timer 1 at 12, timer 2 at 7
    c.set32(of(TCOR, 1), 24);
    c.set32(of(TCNT, 1), 9);
    c.set16(of(TCR, 1), 0x20 | 1);
    CHECK(c.nothing_armed());                                      // it does not run
    c.spend(640);
    c.set8(TSTR, 2);
    CHECK_EQ(c.next(), uint64_t(640 + 64 * 10));
    c.advance(64 * 10 - 1);
    CHECK_EQ(c.pending().level, 0u);
    c.advance(1);
    CHECK_EQ(c.pending().level, 12u);
    CHECK_EQ(c.pending().code, 0x420u);
    CHECK_EQ(c.pending().source, unsigned(kTimer1));
    CHECK_EQ(c.get16(of(TCR, 1)), 0x121u);
    CHECK_EQ(c.get32(of(TCNT, 1)), 24u);
    CHECK(c.nothing_armed());                                      // while the flag is up another round changes nothing
    c.advance(64 * 30);
    CHECK_EQ(c.bus.count(kTimer1), 1u);
    // Cleared, it asks again when it is through the next time: 25 counts for each round, and 30 have passed since the first.
    c.set16(of(TCR, 1), 0x21);
    CHECK_EQ(c.pending().level, 0u);
    CHECK_EQ(c.next(), uint64_t(640 + 64 * (10 + 50)));
    c.advance(64 * 20);
    CHECK_EQ(c.bus.count(kTimer1), 2u);
    // Without the interrupt the flag alone stays.
    c.set16(of(TCR, 1), 0x101);
    CHECK_EQ(c.pending().level, 0u);
    CHECK_EQ(c.get16(of(TCR, 1)), 0x101u);
    c.set16(of(TCR, 1), 0x121);                                    // and is one when it is asked for again
    CHECK_EQ(c.pending().level, 12u);
    // Stopped, nothing comes any more.
    c.set16(of(TCR, 1), 0x21);
    c.set8(TSTR, 0);
    CHECK(c.nothing_armed());
    CHECK_EQ(c.pending().level, 0u);
}

TEST_CASE(a_read_before_the_event_is_run) {
    Rig c;
    c.set16(IPRA, 0xF000);
    c.set32(TCOR, 7);
    c.set32(TCNT, 7);
    c.set16(TCR, 0x20);
    c.set8(TSTR, 1);
    c.spend(16 * 9);                                               // the code has not come back yet, and looks
    CHECK_EQ(c.get16(TCR), 0x120u);
    CHECK_EQ(c.pending().level, 15u);
    CHECK_EQ(c.bus.count(kTimer0), 1u);
    c.advance(0);
    c.advance(16 * 100);
    CHECK_EQ(c.bus.count(kTimer0), 1u);
}

TEST_CASE(stopped_and_started) {
    Rig c;
    c.set32(TCNT, 500);
    c.set8(TSTR, 1);
    c.spend(16 * 100);
    c.set8(TSTR, 0);
    CHECK_EQ(c.get32(TCNT), 400u);
    c.spend(16 * 1000);
    CHECK_EQ(c.get32(TCNT), 400u);
    c.set32(TCNT, 50);
    c.set8(TSTR, 1);
    c.spend(16 * 20);
    c.set8(TSTR, 7);                                               // the others begin, and this one goes on
    CHECK_EQ(c.get32(TCNT), 30u);
    c.spend(16 * 5);
    CHECK_EQ(c.get32(TCNT), 25u);
    CHECK_EQ(c.get32(of(TCNT, 2)), 0xFFFFFFFFu - 5);
    c.set32(TCNT, 1000);                                           // written while it runs
    c.spend(16 * 3);
    CHECK_EQ(c.get32(TCNT), 997u);
}

TEST_CASE(another_clock_in_the_middle) {
    Rig c;
    c.set32(TCOR, 0xFFFFFFFF);
    c.set32(TCNT, 1000);
    c.set16(TCR, 0x20);
    c.set8(TSTR, 1);
    CHECK_EQ(c.next(), uint64_t(16 * 1001));
    c.spend(16 * 100);
    c.set16(TCR, 0x20 | 2);                                        // 100 counts of 16 cycles, now of 256
    CHECK_EQ(c.get32(TCNT), 900u);
    CHECK_EQ(c.next(), uint64_t(1600 / 256 + 901) * 256);
    c.spend(256 * 40);
    CHECK_EQ(c.get32(TCNT), 860u);
    c.set16(TCR, 0x20);
    c.spend(16 * 10);
    CHECK_EQ(c.get32(TCNT), 850u);
}

TEST_CASE(a_loop_that_polls) {
    // Seven cycles a turn, until the flag comes: 1234 counts of 64 cycles, begun at 0.
    Rig c;
    c.set32(TCNT, 1233);
    c.set16(TCR, 1);
    c.set8(TSTR, 1);
    uint32_t before = c.get32(TCNT);
    unsigned turns = 0;
    while (!(c.get16(TCR) & 0x100)) {
        const uint32_t count = c.get32(TCNT);
        if (count > before) break;                                 // it goes down and never back
        before = count;
        c.spend(7);
        ++turns;
    }
    CHECK_EQ(turns, (1234u * 64 + 6) / 7);
}

TEST_CASE(clocks_that_the_console_does_not_have) {
    LogOfChip log;
    Rig c;
    c.set32(TCNT, 100);
    c.set8(TSTR, 1);
    c.set16(TCR, 0x20 | 7);
    c.advance(1000000);
    CHECK_EQ(c.get32(TCNT), 100u);
    CHECK(c.nothing_armed());
    c.set16(TCR, 6);
    CHECK_EQ(log.with("TCR0"), 1u);
    c.set16(TCR, 0);                                               // back to one that it has
    c.spend(16 * 10);
    CHECK_EQ(c.get32(TCNT), 90u);
}

TEST_CASE(half_of_a_register) {
    Rig c;
    c.set32(TCNT, 0x12345678);
    c.set16(TCNT, 0xABCD);
    CHECK_EQ(c.get32(TCNT), 0x1234ABCDu);
    CHECK_EQ(c.get16(TCNT + 2), 0x1234u);
    CHECK_EQ(c.get8(TCNT + 1), 0xABu);
    c.set16(TCNT + 2, 0x7788);
    CHECK_EQ(c.get32(TCNT), 0x7788ABCDu);
}

TEST_MAIN_BEGIN
    RUN(every_clock_counts_at_its_own_pace);
    RUN(through_zero_again_and_again);
    RUN(the_flag);
    RUN(an_interrupt_at_its_time);
    RUN(a_read_before_the_event_is_run);
    RUN(stopped_and_started);
    RUN(another_clock_in_the_middle);
    RUN(a_loop_that_polls);
    RUN(clocks_that_the_console_does_not_have);
    RUN(half_of_a_register);
TEST_MAIN_END
