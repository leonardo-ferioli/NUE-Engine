// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/ps3/system/dialogs.hpp"
#include "nue_legacy/ps3/system/modules.hpp"
#include "nue_legacy/ps3/system/system.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::ps3;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(SystemDesc().cross_confirms);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
