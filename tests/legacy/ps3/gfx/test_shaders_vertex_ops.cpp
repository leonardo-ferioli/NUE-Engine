// Every operation of the vertex program's two units against the same thing written in C++.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {

const Vec4 kNumbers[][3] = {
    {{1.5f, -2.25f, 0, 3}, {-0.5f, 4, 0, -3.5f}, {2, 0.25f, -7, 1}},
    {{0.1f, 0.9f, -1000, 1e-3f}, {0.1f, 0.8f, 1000, 1e3f}, {-1, -2, -3, -4}},
    {{-1, 2, kInfinity, 5}, {1, 2, 5, -kInfinity}, {0, 0, 0, 0}},
};

Vec4 vector_op(uint32_t op, const Vec4 (&n)[3]) {
    return vertex_op([&](VertexProgram& p) {
        for (uint32_t i = 0; i < 3; ++i) p.vec(vp::MOV, R(i), v(i));
        p.vec(op, O(vp::TEX0), R(0), R(1), op == vp::MAD ? R(2) : Operand{});
    }, {n[0], n[1], n[2]});
}
Vec4 scalar_op(uint32_t op, const Vec4& a) {
    return vertex_op([&](VertexProgram& p) { p.sca(op, O(vp::TEX0), v(0)); }, {a});
}
Vec4 each(const Vec4& a, const Vec4& b, const std::function<float(float, float)>& f) { return {f(a[0], b[0]), f(a[1], b[1]), f(a[2], b[2]), f(a[3], b[3])}; }
Vec4 all(float v) { return {v, v, v, v}; }
float dot3(const Vec4& a, const Vec4& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

}  // namespace

TEST_CASE(vector_unit) {
    using Two = std::function<float(float, float)>;
    const struct { uint32_t op; const char* name; Two f; } parts[] = {
        {vp::MOV, "MOV", [](float a, float) { return a; }}, {vp::MUL, "MUL", [](float a, float b) { return a * b; }}, {vp::ADD, "ADD", [](float a, float b) { return a + b; }},
        {vp::MIN, "MIN", [](float a, float b) { return a < b ? a : b; }}, {vp::MAX, "MAX", [](float a, float b) { return a > b ? a : b; }},
        {vp::SLT, "SLT", [](float a, float b) { return a < b ? 1.0f : 0.0f; }}, {vp::SGE, "SGE", [](float a, float b) { return a >= b ? 1.0f : 0.0f; }},
        {vp::SEQ, "SEQ", [](float a, float b) { return a == b ? 1.0f : 0.0f; }}, {vp::SGT, "SGT", [](float a, float b) { return a > b ? 1.0f : 0.0f; }},
        {vp::SLE, "SLE", [](float a, float b) { return a <= b ? 1.0f : 0.0f; }}, {vp::SNE, "SNE", [](float a, float b) { return a != b ? 1.0f : 0.0f; }},
        {vp::SFL, "SFL", [](float, float) { return 0.0f; }}, {vp::STR, "STR", [](float, float) { return 1.0f; }},
        {vp::FLR, "FLR", [](float a, float) { return std::floor(a); }}, {vp::FRC, "FRC", [](float a, float) { return a - std::floor(a); }},
        {vp::SSG, "SSG", [](float a, float) { return a > 0 ? 1.0f : a < 0 ? -1.0f : 0.0f; }},
    };
    for (const auto& n : kNumbers) {
        const Vec4 &a = n[0], &b = n[1], &c3 = n[2];
        for (const auto& p : parts) CHECK_VEC_OF(p.name, vector_op(p.op, n), each(a, b, p.f));
        CHECK_VEC_OF("MAD", vector_op(vp::MAD, n), (Vec4{a[0] * b[0] + c3[0], a[1] * b[1] + c3[1], a[2] * b[2] + c3[2], a[3] * b[3] + c3[3]}));
        CHECK_VEC_OF("DP3", vector_op(vp::DP3, n), all(dot3(a, b)));
        CHECK_VEC_OF("DPH", vector_op(vp::DPH, n), all(dot3(a, b) + b[3]));
        CHECK_VEC_OF("DP4", vector_op(vp::DP4, n), all(dot3(a, b) + a[3] * b[3]));
        CHECK_VEC_OF("DST", vector_op(vp::DST, n), (Vec4{1, a[1] * b[1], a[2], b[3]}));
    }
}

// Of a number and a NaN the number is left; a NaN is unequal to everything and neither less nor greater.
TEST_CASE(not_a_number) {
    const Vec4 n[3] = {{kNaN, 1, kNaN, 2}, {3, kNaN, kNaN, 2}, {}};
    CHECK_VEC_OF("MIN", vector_op(vp::MIN, n), (Vec4{3, 1, kNaN, 2}));
    CHECK_VEC_OF("MAX", vector_op(vp::MAX, n), (Vec4{3, 1, kNaN, 2}));
    CHECK_VEC_OF("SLT", vector_op(vp::SLT, n), (Vec4{0, 0, 0, 0}));
    CHECK_VEC_OF("SGE", vector_op(vp::SGE, n), (Vec4{0, 0, 0, 1}));
    CHECK_VEC_OF("SEQ", vector_op(vp::SEQ, n), (Vec4{0, 0, 0, 1}));
    CHECK_VEC_OF("SNE", vector_op(vp::SNE, n), (Vec4{1, 1, 1, 0}));
}

TEST_CASE(scalar_unit) {
    CHECK_VEC(scalar_op(vp::SMOV, {1, -2, 3, -4}), {1, -2, 3, -4});
    for (const float x : {4.0f, -0.5f, 1e-3f, 12345.0f}) CHECK_VEC_OF("RCP", scalar_op(vp::RCP, {x, 9, 9, 9}), all(1 / x));
    CHECK_VEC(scalar_op(vp::RCP, {0, 1, 1, 1}), {kInfinity, kInfinity, kInfinity, kInfinity});
    CHECK_VEC(scalar_op(vp::RCP, {-0.0f, 1, 1, 1}), {-kInfinity, -kInfinity, -kInfinity, -kInfinity});
    CHECK_VEC(scalar_op(vp::RCC, {4, 1, 1, 1}), {0.25f, 0.25f, 0.25f, 0.25f});
    CHECK_VEC_OF("RCC of 0", scalar_op(vp::RCC, {0, 1, 1, 1}), all(1.884467e+19f));
    CHECK_VEC_OF("RCC of -0", scalar_op(vp::RCC, {-0.0f, 1, 1, 1}), all(-1.884467e+19f));
    CHECK(scalar_op(vp::RCC, {1e30f, 1, 1, 1})[0] == 5.42101e-20f);
    for (const float x : {4.0f, -4.0f, 0.01f, 1e6f}) CHECK_VEC_OF("RSQ", scalar_op(vp::RSQ, {x, 9, 9, 9}), all(1 / std::sqrt(std::fabs(x))));
    const float root = scalar_op(vp::RSQ, {0, 1, 1, 1})[0];
    CHECK(std::isfinite(root) && root > 9e18f);                                // so that x * RSQ(x * x) is 0 for 0
    for (const float x : {8.0f, 0.1f, 1e10f}) CHECK_VEC_OF("LG2", scalar_op(vp::LG2, {x, 9, 9, 9}), all(std::log2(x)));
    CHECK_VEC_OF("LG2 of 0", scalar_op(vp::LG2, {0, 1, 1, 1}), all(-kInfinity));
    CHECK_VEC_OF("LG2 of -1", scalar_op(vp::LG2, {-1, 1, 1, 1}), all(kNaN));
    for (const float x : {0.0f, 3.5f, -7.25f}) {
        CHECK_VEC_OF("EX2", scalar_op(vp::EX2, {x, 9, 9, 9}), all(std::exp2(x)));
        CHECK_VEC_OF("SIN", scalar_op(vp::SIN, {x, 9, 9, 9}), all(std::sin(x)));
        CHECK_VEC_OF("COS", scalar_op(vp::COS, {x, 9, 9, 9}), all(std::cos(x)));
        CHECK_VEC_OF("EXP", scalar_op(vp::EXP, {x, 9, 9, 9}), (Vec4{std::exp2(std::floor(x)), x - std::floor(x), std::exp2(x), 1}));
    }
    CHECK_VEC(scalar_op(vp::LOG, {10, 1, 1, 1}), {3, 1.25f, 3.321928f, 1});
    CHECK_VEC(scalar_op(vp::LOG, {-0.375f, 1, 1, 1}), {-2, 1.5f, -1.415037f, 1});
    CHECK_VEC(scalar_op(vp::LOG, {0, 1, 1, 1}), {-kInfinity, 1, -kInfinity, 1});
}

TEST_CASE(light) {
    CHECK_VEC(scalar_op(vp::LIT, {0.5f, 0.25f, 9, 2}), {1, 0.5f, 0.0625f, 1});
    CHECK_VEC(scalar_op(vp::LIT, {-0.5f, 0.25f, 9, 2}), {1, 0, 0, 1});        // the light stands behind
    CHECK_VEC(scalar_op(vp::LIT, {0.5f, -0.25f, 9, 2}), {1, 0.5f, 0, 1});
    CHECK_VEC(scalar_op(vp::LIT, {0.5f, 0, 9, 0}), {1, 0.5f, 1, 1});          // 0 to the power of 0
    CHECK_VEC(scalar_op(vp::LIT, {0.5f, 0.99f, 9, 500}), {1, 0.5f, std::pow(0.99f, 127.99609375f), 1});
}

TEST_CASE(sources) {
    const std::vector<Vec4> in = {{1, -2, 3, -4}, {10, 20, 30, 40}};
    const auto moved = [&](const Operand& o) { return vertex_op([&](VertexProgram& p) { p.vec(vp::MOV, R(4), v(0)); p.vec(vp::MOV, O(vp::TEX0), o); }, in); };
    CHECK_VEC(moved(R(4)), {1, -2, 3, -4});
    CHECK_VEC(moved(R(4).sw("wzyx")), {-4, 3, -2, 1});
    CHECK_VEC(moved(R(4).y()), {-2, -2, -2, -2});
    CHECK_VEC(moved(-R(4)), {-1, 2, -3, 4});
    CHECK_VEC(moved(abs(R(4))), {1, 2, 3, 4});
    CHECK_VEC(moved(-abs(R(4).sw("yyxw"))), {-2, -2, -1, -4});
    CHECK_VEC(moved(v(1).sw("xxyz")), {10, 10, 20, 30});
    // The same modifiers on the second and the third source, whose bits lie elsewhere.
    CHECK_VEC(vertex_op([](VertexProgram& p) {
        p.vec(vp::MOV, R(0), v(0));
        p.vec(vp::MOV, R(1), v(1));
        p.vec(vp::MAD, O(vp::TEX0), R(0), -abs(R(0).sw("yxwz")), R(1).sw("wwxy"));
    }, in), {1 * -2 + 40, -2 * -1 + 40, 3 * -4 + 10, -4 * -3 + 20});
}

TEST_CASE(masks_and_saturation) {
    CHECK_VEC(vertex_op([](VertexProgram& p) {
        p.vec(vp::MOV, R(1), v(1));
        p.vec(vp::MOV, R(1, "yw"), v(0));
        p.vec(vp::MOV, O(vp::TEX0, "xyz"), R(1));
        p.vec(vp::MOV, O(vp::TEX0, "w"), R(1).w()).sat();
    }, {{1, 2, 3, 4}, {5, 6, 7, 8}}), {5, 2, 7, 1});
}

// Both units read before either writes, and an instruction may write a register and an output.
TEST_CASE(two_units_in_one_slot) {
    CHECK_VEC(vertex_op([](VertexProgram& p) {
        p.vec(vp::MOV, R(1), v(0));
        p.vec(vp::MUL, R(1, "xyz"), R(1), R(1)).with(vp::RCP, R(1, "w"), R(1).x());       // the old R1.x
        p.vec(vp::MOV, O(vp::TEX0), R(1));
    }, {{4, 5, 6, 7}}), {16, 25, 36, 0.25f});
    CHECK_VEC(vertex_op([](VertexProgram& p) {
        p.vec(vp::MOV, R(1), v(0));
        p.vec(vp::MUL, O(vp::TEX0, "xyz"), R(1), R(1)).with(vp::SMOV, R(1, "x"), R(1).y());
        p.vec(vp::MOV, O(vp::TEX0, "w"), R(1).x());
    }, {{4, 5, 6, 7}}), {16, 25, 36, 5});
}

TEST_CASE(unknown_operations_are_named) {
    VertexProgram p;
    p.vec(30, R(0), v(0)).end();
    VertexKey key;
    CHECK(scan_vertex_program(p.words(), 0, key));
    const Translated t = translate_vertex(key);
    CHECK_STR(t.error.c_str(), "vertex program: vector operation 30");
    CHECK(t.shader.spirv.empty());
}

TEST_MAIN_BEGIN
RUN(vector_unit);
RUN(not_a_number);
RUN(scalar_unit);
RUN(light);
RUN(sources);
RUN(masks_and_saturation);
RUN(two_units_in_one_slot);
RUN(unknown_operations_are_named);
TEST_MAIN_END
