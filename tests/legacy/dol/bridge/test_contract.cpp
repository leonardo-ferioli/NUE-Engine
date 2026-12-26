// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/dol/bridge/bus.hpp"
#include "nue_legacy/dol/bridge/guest.hpp"
#include "nue_legacy/dol/bridge/testing.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::dol;
using namespace nue::legacy;

TEST_CASE(contract) {
    TestMachine m;
    int order = 0;
    m.clock.after(20, [&] { order = order * 10 + 2; });
    m.clock.after(10, [&] { order = order * 10 + 1; m.clock.after(5, [&] { order = order * 10 + 3; }); });
    const Clock::Event never = m.clock.after(12, [&] { order = 99; });
    m.clock.cancel(never);
    m.clock.advance(30);
    CHECK_EQ(order, 132);
    m.interrupts.set(Interrupt::Video, true);
    CHECK(m.interrupts.is(Interrupt::Video) && !m.interrupts.is(Interrupt::Disc));
    CHECK(m.memory.at(0x80000000, 4) == m.memory.at(0xC0000000, 4) && !m.memory.at(0x01800000, 1) && !m.memory.at(0x10000000, 1));
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
