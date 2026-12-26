// The public headers of this module compile by themselves, all of the console's together.
#include "nue_legacy/ps3/console/console.hpp"
#include "nue_test.h"

TEST_CASE(contract) {
    const nue::legacy::ps3::ConsoleDesc desc{};
    CHECK(desc.pads == nullptr);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
