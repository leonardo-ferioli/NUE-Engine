// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/ps3/spurs/spurs.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::ps3;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(std::is_abstract_v<Spurs> || std::has_virtual_destructor_v<Spurs>);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
