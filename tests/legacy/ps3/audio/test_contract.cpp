// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/ps3/audio/audio.hpp"
#include "nue_legacy/ps3/audio/ports.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::ps3;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK_EQ(audio::kBlock * 1000000 / audio::kRate, 5333u);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
