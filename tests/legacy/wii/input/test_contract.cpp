// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wii/input/input.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wii;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(RemoteState().extension == Extension::Nunchuk);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
