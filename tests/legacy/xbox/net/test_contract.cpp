#include "legacy/xbox/test_machine.hpp"
#include "nue_legacy/xbox/net/ethernet.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;

TEST_CASE(no_cable) {
    xbox_test::TestMachine machine;
    net::Ethernet ethernet(machine);
    CHECK_EQ(ethernet.link_state(), 0u);
    CHECK_EQ(ethernet.read(0x000, 4), 0u);
    CHECK(!machine.line(kIrqNet));
}

TEST_MAIN_BEGIN
    RUN(no_cable);
TEST_MAIN_END
