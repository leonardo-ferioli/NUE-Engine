// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wiiu/net/net.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wiiu;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(NetDesc().reach == Reach::Machine);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
