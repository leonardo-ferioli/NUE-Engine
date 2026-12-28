// Four pixels side by side: the changes between them, and what happens when they do not go the same way.
#include "kit.hpp"

using namespace kit;

using Quad = std::array<Invocation, 4>;

// The pixels in their order: (x, y), (x + 1, y), (x, y + 1), (x + 1, y + 1).
static Quad quad_of(float a, float b, float c, float d) {
    Quad q;
    const float values[] = {a, b, c, d};
    for (size_t i = 0; i < 4; ++i) q[i].inputs[0] = floats(values[i]);
    return q;
}
static bool run(const Words& module, Quad& quad) {
    Evaluator e;
    std::string error;
    if (e.load(module, &error) && e.run_quad(quad, &error)) return true;
    std::printf("  %s\n%s", error.c_str(), disassemble(module).c_str());
    return false;
}
static bool all_are(const Quad& q, uint32_t location, float a, float b, float c, float d) {
    const float values[] = {a, b, c, d};
    bool good = true;
    for (size_t i = 0; i < 4; ++i) good &= same(F(values[i]), q[i].outputs.at(location), "pixel " + std::to_string(i) + ", location " + std::to_string(location));
    return good;
}
static size_t notes(const Quad& q) { size_t n = 0; for (const Invocation& i : q) n += i.undefined.size(); return n; }

TEST_CASE(changes) {
    Shader s;
    s.capability(CapDerivativeControl);
    const Id f = s.t_float(), x = s.input(0, f);
    const uint32_t ops[] = {OpDPdx, OpDPdy, OpFwidth, OpDPdxFine, OpDPdyFine, OpFwidthFine, OpDPdxCoarse, OpDPdyCoarse, OpFwidthCoarse};
    for (uint32_t i = 0; i < 9; ++i) s.give(i, s.op_id(ops[i], f, {x}), F(0));
    const Words module = s.done();
    Quad q = quad_of(1, 3, 10, 5);
    CHECK(run(module, q));
    for (const uint32_t usual : {0u, 6u}) {                           // the usual ones are the coarse ones here
        CHECK(all_are(q, usual, 2, 2, 2, 2));
        CHECK(all_are(q, usual + 1, 9, 9, 9, 9));
        CHECK(all_are(q, usual + 2, 11, 11, 11, 11));
    }
    CHECK(all_are(q, 3, 2, 2, -5, -5));
    CHECK(all_are(q, 4, 9, 2, 9, 2));
    CHECK(all_are(q, 5, 11, 4, 14, 7));
    CHECK(notes(q) == 0);
    Invocation alone;                                                 // one pixel has no neighbours
    alone.inputs[0] = floats(3);
    CHECK(kit::run(module, alone) && same(F(0), alone.outputs[0], "a change") && alone.undefined.empty());
}

TEST_CASE(textures) {
    Shader s;
    s.capability(CapImageQuery);
    const Id f = s.t_float(), v2 = s.t_vec(f, 2), v4 = s.t_vec(f, 4), type = s.type(OpTypeSampledImage, {s.type(OpTypeImage, {f, 1, 0, 0, 0, 1, 0})}), image = s.buffer(UniformConstant, type, 0);
    const Id at = s.input(0, v2), what = s.load(type, image);
    s.give(0, s.op_id(OpImageSampleImplicitLod, v4, {what, at}), F(0, 0, 0, 0));
    s.give(1, s.op_id(OpImageQueryLod, v2, {what, at}), F(0, 0));
    const Words module = s.done();
    Quad q;
    const float step = 4.0f / 256;
    for (size_t i = 0; i < 4; ++i) {
        q[i].inputs[0] = floats(float(i & 1) * step, float(i >> 1) * step / 2);
        q[i].images[0] = {256, 256, 1, 1, 9, 1};
        q[i].sample = [](const SampleRequest& r) { return Vec4{r.has_gradient ? 1.0f : 0.0f, r.dx[0], r.dy[1], r.dx[1] + r.dy[0]}; };
    }
    CHECK(run(module, q));
    for (Invocation& pixel : q) CHECK(same(F(1, step, step / 2, 0), pixel.outputs[0], "the gradient") && same(F(2, 2), pixel.outputs[1], "the level") && pixel.undefined.empty());
}

// Two pixels ask for a change and two do not: what a card answers then is anybody's guess. Here it is 0, and the pixel says so.
TEST_CASE(apart) {
    Shader s;
    const Id f = s.t_float(), x = s.input(0, f), out = s.output(0, f), asks = s.new_id(), after = s.new_id();
    s.op(OpStore, {out, s.f32(-1)});
    s.choose(s.op_id(OpFOrdLessThan, s.t_bool(), {x, s.f32(5)}), asks, after, after);
    s.begin(asks);
    s.op(OpStore, {out, s.op_id(OpDPdx, f, {x})});
    s.go(after);
    s.begin(after);
    s.give(1, s.op_id(OpDPdy, f, {x}), F(0));                          // together again
    Quad q = quad_of(1, 3, 10, 20);
    CHECK(run(s.done(), q));
    CHECK(all_are(q, 0, 0, 0, -1, -1));
    CHECK(all_are(q, 1, 9, 9, 9, 9));
    CHECK(notes(q) == 2 && q[0].undefined.size() == 1 && has(q[0].undefined[0], "OpDPdx: the four pixels did not come here together"));
}

// Pixels that leave a loop at different turns: as long as all four are in it, they meet turn by turn.
TEST_CASE(loops_of_different_length) {
    Shader s;
    const Id f = s.t_float(), i32 = s.t_int(), x = s.input(0, f), n = s.input(1, i32, true), i = s.local(i32, s.i32(0)), sum = s.local(f, s.f32(0));
    const Id header = s.new_id(), body = s.new_id(), onward = s.new_id(), after = s.new_id();
    s.go(header);
    s.begin(header);
    s.loop(s.op_id(OpSLessThan, s.t_bool(), {s.load(i32, i), n}), body, after, after, onward);
    s.begin(body);
    const Id scaled = s.op_id(OpFMul, f, {x, s.op_id(OpConvertSToF, f, {s.op_id(OpIAdd, i32, {s.load(i32, i), s.i32(1)})})});
    s.op(OpStore, {sum, s.op_id(OpFAdd, f, {s.load(f, sum), s.op_id(OpDPdx, f, {scaled})})});
    s.go(onward);
    s.begin(onward);
    s.op(OpStore, {i, s.op_id(OpIAdd, i32, {s.load(i32, i), s.i32(1)})});
    s.go(header);
    s.begin(after);
    s.give(0, s.load(f, sum), F(0));
    s.give(1, s.op_id(OpDPdy, f, {x}), F(0));
    const Words module = s.done();
    Quad q = quad_of(1, 3, 10, 20);
    for (size_t p = 0; p < 4; ++p) q[p].inputs[1] = words(3);
    CHECK(run(module, q) && all_are(q, 0, 12, 12, 12, 12) && notes(q) == 0);       // 2 * (1 + 2 + 3)
    for (size_t p = 0; p < 4; ++p) q[p].inputs[1] = words(p + 1);
    CHECK(run(module, q) && all_are(q, 0, 2, 2, 2, 2) && all_are(q, 1, 9, 9, 9, 9) && notes(q) == 3);
}

TEST_CASE(a_pixel_that_fails) {
    Shader s;
    const Id f = s.t_float(), x = s.input(0, f), i = s.op_id(OpConvertFToS, s.t_int(), {x}), numbers = s.global(Private, s.t_array(f, 3));
    s.give(0, s.load(f, s.at(Private, f, numbers, {i})), F(0));
    const Words module = s.done();
    Quad q = quad_of(0, 1, 3, 2);
    Evaluator e;
    std::string error;
    CHECK(!e.run_quad(q, &error) && has(error, "no module is loaded"));
    CHECK(e.load(module) && !e.run_quad(q, &error) && has(error, "pixel 2: word ") && has(error, "OpAccessChain: index 3 into"));
}

TEST_MAIN_BEGIN
RUN(changes);
RUN(textures);
RUN(apart);
RUN(loops_of_different_length);
RUN(a_pixel_that_fails);
TEST_MAIN_END
