// Division and square root as the BIOSes give them.
#include "nue_legacy/handheld/arithmetic.hpp"
#include "nue_test.h"

#include <climits>

using namespace nue::legacy;

TEST_CASE(division) {
    const auto is = [](int32_t n, int32_t d, int32_t q, int32_t r, uint32_t m) {
        const handheld::Division v = handheld::divide(n, d);
        return v.quotient == q && v.remainder == r && v.magnitude == m;
    };
    CHECK(is(7, 2, 3, 1, 3));
    CHECK(is(-7, 2, -3, -1, 3));
    CHECK(is(7, -2, -3, 1, 3));
    CHECK(is(INT_MIN, -1, INT_MIN, 0, 0x80000000u));
    CHECK(is(INT_MIN, 1, INT_MIN, 0, 0x80000000u));
    CHECK(is(0, 0, 1, 0, 1) && is(-1, 0, -1, -1, 1));
}

TEST_CASE(roots) {
    CHECK_EQ(handheld::square_root(0), 0u);
    CHECK_EQ(handheld::square_root(0xFFFFFFFFu), 0xFFFFu);
    for (uint32_t r = 1; r < 0x10000; r += 13) {
        CHECK_EQ(handheld::square_root(r * r), r);
        CHECK_EQ(handheld::square_root(r * r - 1), r - 1);
    }
}

TEST_MAIN_BEGIN
RUN(division);
RUN(roots);
TEST_MAIN_END
