// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wiiu/loader/rpx.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wiiu;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(Module().info.tls_module == -1 && kHostFunctions < kData);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
