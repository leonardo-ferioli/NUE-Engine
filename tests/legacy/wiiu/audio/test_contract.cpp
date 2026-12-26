// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wiiu/audio/audio.hpp"
#include "nue_legacy/wiiu/audio/ax.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wiiu;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(ax::Voice().envelope.volume == 0x8000);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
