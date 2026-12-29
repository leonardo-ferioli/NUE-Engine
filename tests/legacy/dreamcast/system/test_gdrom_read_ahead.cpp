// When sectors are there: a disc that turns with 100 cycles a sector, 1000 for a seek, and room for five sectors.
#include "gdrom_support.hpp"
#include "nue_test.h"

#include "gdrom/read_ahead.hpp"

using nue::legacy::dreamcast::system::gdrom::ReadAhead;

TEST_CASE(one_after_the_other) {
    ReadAhead a(100, 1000, 5);
    a.ask(300, 4, 50);
    CHECK_EQ(a.ready(300), 1150u);
    CHECK_EQ(a.ready(303), 1450u);
    a.ask(304, 2, 1450);                                           // at once: no seek, as fast as the disc turns
    CHECK_EQ(a.ready(304), 1550u);
    CHECK_EQ(a.ready(305), 1650u);
    a.ask(306, 10, 1900);                                          // it went on alone: 306 came at 1750, 307 at 1850
    CHECK_EQ(a.ready(306), 1750u);
    CHECK_EQ(a.ready(315), 2650u);
}

TEST_CASE(until_it_is_full) {
    ReadAhead a(100, 1000, 5);
    a.ask(300, 1, 0);
    CHECK_EQ(a.ready(300), 1100u);
    a.ask(301, 8, 50000);                                          // five are there, and no more: the disc goes on when somebody takes them
    CHECK(a.ready(305) <= 50000);
    CHECK_EQ(a.ready(306), 50100u);
    CHECK_EQ(a.ready(308), 50300u);
    a.end_at(303);                                                 // it was given up there. What was read is kept
    a.ask(303, 1, 50400);
    CHECK(a.ready(303) <= 50400);
}

TEST_CASE(somewhere_else) {
    ReadAhead a(100, 1000, 5);
    a.ask(300, 1, 0);
    a.ask(306, 1, 2000);                                           // five are kept, and this is the one behind them
    CHECK_EQ(a.ready(306), 2100u);
    a.ask(313, 1, 3000);
    CHECK_EQ(a.ready(313), 4100u);
    a.ask(313, 1, 5000);                                           // back, if only by one
    CHECK_EQ(a.ready(313), 6100u);
    a.leave();
    a.ask(314, 1, 7000);
    CHECK_EQ(a.ready(314), 8100u);
}

TEST_CASE(without_time) {
    ReadAhead a(0, 0, 5);
    a.ask(300, 100, 10);
    CHECK_EQ(a.ready(399), 10u);
    a.ask(1000, 100, 20);
    CHECK_EQ(a.ready(1099), 20u);
    a.ask(1100, 1, 90);
    CHECK(a.ready(1100) <= 90);
}

TEST_MAIN_BEGIN
    RUN(one_after_the_other);
    RUN(until_it_is_full);
    RUN(somewhere_else);
    RUN(without_time);
TEST_MAIN_END
