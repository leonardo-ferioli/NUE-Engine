// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/wiiu/gfx/gfx.hpp"
#include "nue_legacy/wiiu/gfx/latte.hpp"
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "nue_legacy/wiiu/gfx/surfaces.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::wiiu;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK(latte::ShaderKey() == latte::ShaderKey() && latte::Surface().format == 0x1A);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
