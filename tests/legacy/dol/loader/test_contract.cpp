// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/dol/loader/disc.hpp"
#include "nue_legacy/dol/loader/executables.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::dol;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(kRel24 == 10 && sizeof(RelRelocation) >= 12);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
