// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/dol/system/chips.hpp"
#include "nue_legacy/dol/system/expansion.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::dol;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK_EQ(ProcessorInterface::kBase, 0x0C003000u);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
