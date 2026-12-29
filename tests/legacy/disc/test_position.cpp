// Positions and BCD, against what the standard says about them: 75 sectors in a second, and sector 0 at 0:02:00.
#include "nue_legacy/disc/disc.hpp"
#include "nue_test.h"

using namespace nue::legacy::disc;

TEST_CASE(bcd_both_ways) {
    CHECK_EQ(int(to_bcd(0)), 0x00);
    CHECK_EQ(int(to_bcd(9)), 0x09);
    CHECK_EQ(int(to_bcd(10)), 0x10);
    CHECK_EQ(int(to_bcd(74)), 0x74);
    CHECK_EQ(int(to_bcd(99)), 0x99);
    CHECK_EQ(int(from_bcd(0x59)), 59);
    for (int v = 0; v < 100; ++v) CHECK_EQ(int(from_bcd(to_bcd(uint8_t(v)))), v);
}

static void check_position(uint32_t sector, int minute, int second, int frame) {
    const Position p = position_of(sector);
    CHECK_EQ(int(p.minute), minute);
    CHECK_EQ(int(p.second), second);
    CHECK_EQ(int(p.frame), frame);
    CHECK_EQ(sector_of(p), sector);
}

TEST_CASE(positions) {
    check_position(0, 0, 2, 0);
    check_position(16, 0, 2, 16);                                  // where the volume descriptor is
    check_position(74, 0, 2, 74);
    check_position(75, 0, 3, 0);
    check_position(58 * 75 - 1, 0, 59, 74);
    check_position(58 * 75, 1, 0, 0);
    check_position(333000 - 150, 74, 0, 0);                        // a disc of 74 minutes
    check_position(99 * 4500 + 59 * 75 + 74 - 150, 99, 59, 74);    // the last one that BCD can say
    check_position(uint32_t(-150), 0, 0, 0);                       // before sector 0
    check_position(uint32_t(-1), 0, 1, 74);
}

TEST_CASE(every_position_has_one_sector) {
    for (uint32_t sector = 0; sector < 360000; sector += 7) if (sector_of(position_of(sector)) != sector) { CHECK_EQ(sector_of(position_of(sector)), sector); return; }
    CHECK(true);
}

TEST_MAIN_BEGIN
    RUN(bcd_both_ways);
    RUN(positions);
    RUN(every_position_has_one_sector);
TEST_MAIN_END
