// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/ps3/bridge/lock_lines.hpp"
#include "nue_legacy/ps3/bridge/regions.hpp"
#include "nue_legacy/ps3/bridge/runtime.hpp"
#include "nue_legacy/ps3/bridge/services.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::ps3;
using namespace nue::legacy;

TEST_CASE(contract) {
    const Export table[] = {{"cellPadInit", nullptr, Status::Missing}};
    CHECK(table[0].id == 0 && kLine == 128 && kLayer >= kStacks);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
