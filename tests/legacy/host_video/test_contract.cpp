// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/host_video/decoder.hpp"
#include "nue_test.h"

using namespace nue::legacy;
using namespace nue::legacy::host_video;

TEST_CASE(contract) {
    CHECK(StreamInfo().width == 0 && Picture().y.empty());
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
