// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/ps3/gfx/gfx.hpp"
#include "nue_legacy/ps3/gfx/rsx.hpp"
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "nue_legacy/ps3/gfx/textures.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::ps3;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(rsx::FragmentKey() == rsx::FragmentKey() && rsx::VertexKey() == rsx::VertexKey() && rsx::State()[rsx::Flip] == 0);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
