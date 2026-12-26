// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/gamecube/system/system.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::gamecube;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK_EQ(DiscInterface::kBase, 0x0C006000u);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
