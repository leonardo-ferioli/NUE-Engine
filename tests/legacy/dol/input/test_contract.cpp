// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/dol/input/serial.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::dol;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(PadState().stick_x == 128 && PadState::Start == 0x1000);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
