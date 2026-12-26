// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wiiu/bridge/cores.hpp"
#include "nue_legacy/wiiu/bridge/runtime.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wiiu;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(GuestThread().priority == 16 && kMem1 == 0xF4000000);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
