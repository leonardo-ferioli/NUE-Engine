// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/atrac/atrac.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::atrac;

TEST_CASE(contract) {
    CHECK_EQ(frame_samples(Codec::Atrac3plus), 2048u);
    CHECK_EQ(frame_samples(Codec::Atrac3), 1024u);
    CHECK(File().stream.channels == 2);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
