// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wii/bridge/guest.hpp"
#include "nue_legacy/wii/bridge/ios.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wii;
using namespace nue::legacy;

TEST_CASE(contract) {
    int answers = 0;
    const IosReply reply([&](int32_t r) { answers += r; });
    reply(5);
    reply(7);                                                    // the second one does nothing
    CHECK_EQ(answers, 5);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
