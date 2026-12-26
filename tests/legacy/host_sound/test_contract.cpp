// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/host_sound/output.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::host_sound;

TEST_CASE(contract) {
    CHECK(Format().channels == 2 && Format().rate == 48000);
    CHECK(Push::State().ratio == 1);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
