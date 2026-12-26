// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wii/system/system.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wii;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(Settings().language == 1);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
