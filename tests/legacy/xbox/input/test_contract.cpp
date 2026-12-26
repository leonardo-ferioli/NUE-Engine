#include "legacy/xbox/test_machine.hpp"
#include "nue_legacy/xbox/input/usb.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;

TEST_CASE(quiet) {
    xbox_test::TestMachine machine;
    input::Usb usb(machine, {.pad = [](unsigned) { return input::Pad{}; }});
    machine.advance(10'000'000);
    CHECK(!machine.line(kIrqUsb0) && !machine.line(kIrqUsb1));                  // nobody enabled an interrupt
    CHECK(&usb.controller(0) != &usb.controller(1));
}

TEST_MAIN_BEGIN
    RUN(quiet);
TEST_MAIN_END
