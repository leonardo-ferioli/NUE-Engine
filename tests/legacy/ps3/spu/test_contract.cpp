// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/ps3/spu/spu.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::ps3;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(sizeof(cell_spu::SPUContext) % 64 == 0);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
