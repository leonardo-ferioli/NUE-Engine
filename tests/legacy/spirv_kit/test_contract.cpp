// The public headers of this module compile by themselves and say what the other modules rely on.
#include "nue_legacy/spirv_kit/evaluate.hpp"
#include "nue_legacy/spirv_kit/module.hpp"
#include "nue_test.h"

#include <type_traits>

using namespace nue::legacy::spirv;
using namespace nue::legacy;

TEST_CASE(contract) {
    Module m;
    m.capability(CapShader);
    const Id t = m.t_vec(m.t_float(), 4), out = m.global(Output, t);
    m.decorate(out, {DecLocation, 0});
    CHECK(m.f32(1) == m.f32(1) && m.f32(1) != m.f32(0));
    m.op(OpStore, {out, m.constant(OpConstantComposite, t, {m.f32(1), m.f32(0), m.f32(0), m.f32(1)})});
    m.op(OpReturn, {});
    m.execution_mode({7});                                       // OriginUpperLeft
    const std::vector<uint32_t> words = m.finish(kFragment);
    CHECK(words.size() > 20 && words[0] == 0x07230203 && words[3] > out);
}

TEST_MAIN_BEGIN
RUN(contract);
TEST_MAIN_END
