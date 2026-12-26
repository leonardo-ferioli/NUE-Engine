// Pixel programs: what the builder writes, what check() refuses, and a hash that does not change from one host to another.
#include "nue_legacy/raster/program.hpp"
#include "nue_test.h"

using namespace nue::legacy::raster;

static PixelProgram modulate() {
    ProgramBuilder b;
    auto texel = b.sample(1, b.texcoord());
    auto color = b.mul(texel, b.color0());
    b.discard(b.less(ProgramBuilder::alpha(color), b.constant(2)));
    b.output(b.join(color, b.value(1)));
    return b.finish("modulate");
}

TEST_CASE(builder) {
    const PixelProgram p = modulate();
    CHECK_STR(p.check().c_str(), "");
    CHECK_EQ(p.operations.size(), size_t(5));
    CHECK_EQ(int(p.samplers()), 2);
    CHECK_EQ(p.constants(), 3u);
    CHECK(!p.reads_target());
    CHECK(p.color.source == Source::temp);
    CHECK(p.hash() == modulate().hash());
}

TEST_CASE(hash_tells_programs_apart) {
    ProgramBuilder a, b;
    a.output(a.mul(a.color0(), a.value(0.5f)));
    b.output(b.mul(b.color0(), b.value(0.25f)));
    CHECK(a.finish("a").hash() != b.finish("a").hash());
    ProgramBuilder c, d;
    c.output(ProgramBuilder::red(c.color0()));
    d.output(d.color0());
    CHECK(c.finish("").hash() != d.finish("").hash());
}

TEST_CASE(lanes_add_up) {
    ProgramBuilder b;
    const auto v = ProgramBuilder::swizzle(ProgramBuilder::swizzle(b.color0(), 3, 2, 1, 0), 0, 0, 3, 3);
    CHECK_EQ(int(v.lanes[0]), 3);
    CHECK_EQ(int(v.lanes[2]), 0);
}

TEST_CASE(refusals) {
    PixelProgram p;
    Operation o;
    o.op = Op::mov;
    o.a.source = Source::temp;                       // temp 0 is not written yet
    p.operations.push_back(o);
    CHECK(!p.check().empty());
    p.operations[0].a.source = Source::constant;
    p.operations[0].a.index = PixelProgram::kMaxConstants;
    CHECK(!p.check().empty());
    p.operations[0].a.index = 0;
    CHECK(!p.check().empty());                       // the colour is an immediate that is not there
    p.color.source = Source::temp;
    CHECK_STR(p.check().c_str(), "");
    p.operations.push_back(p.operations[0]);          // the same temp again
    CHECK(!p.check().empty());
}

TEST_MAIN_BEGIN
RUN(builder);
RUN(hash_tells_programs_apart);
RUN(lanes_add_up);
RUN(refusals);
TEST_MAIN_END
