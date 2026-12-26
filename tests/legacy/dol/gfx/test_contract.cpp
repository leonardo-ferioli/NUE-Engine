// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/dol/gfx/processor.hpp"
#include "nue_legacy/dol/gfx/shader.hpp"
#include "nue_legacy/dol/gfx/state.hpp"
#include "nue_legacy/dol/gfx/stream.hpp"
#include "nue_legacy/dol/gfx/texture.hpp"
#include "nue_legacy/dol/gfx/vertex.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::dol;
using namespace nue::legacy;

TEST_CASE(contract) {
    CHECK_EQ(sizeof(gx::Vertex), size_t(12 + 12 + 36 + 8 + 64));
    CHECK(gx::VertexKey() == gx::VertexKey() && gx::PixelKey() == gx::PixelKey());
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
