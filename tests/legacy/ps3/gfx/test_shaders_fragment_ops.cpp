// Every operation of a fragment program that is no texture lookup and no branch, against the same thing written in C++.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {

// `write` finds its sources in R1, R2 and R3 and leaves its result in R0.
Vec4 fragment_op(const std::function<void(FragmentCode&)>& write, const std::array<Vec4, 3>& sources) {
    FragmentRun r;
    FragmentCode f;
    for (uint32_t i = 0; i < 3; ++i) {
        r.tex(i, sources[i]);
        f.op(fp::MOV, R(i + 1), f_in(fp::TEX0 + i));
    }
    write(f);
    f.op(fp::MOV, R(0), R(0)).end();
    return r.run(f) ? r.color() : Vec4{kNaN, kNaN, kNaN, kNaN};
}
Vec4 op(uint32_t what, const Vec4& a, const Vec4& b = {}, const Vec4& third = {}) {
    return fragment_op([&](FragmentCode& f) { f.op(what, R(0), R(1), R(2), R(3)); }, {a, b, third});
}
Vec4 each(const Vec4& a, const Vec4& b, const std::function<float(float, float)>& f) { return {f(a[0], b[0]), f(a[1], b[1]), f(a[2], b[2]), f(a[3], b[3])}; }
Vec4 all(float v) { return {v, v, v, v}; }
float dot(const Vec4& a, const Vec4& b, uint32_t n) { float s = 0; for (uint32_t i = 0; i < n; ++i) s += a[i] * b[i]; return s; }

const Vec4 kNumbers[][3] = {
    {{1.5f, -2.25f, 0, 3}, {-0.5f, 4, 0, -3.5f}, {2, 0.25f, -7, 1}},
    {{0.1f, 0.9f, -1000, 1e-3f}, {0.1f, 0.8f, 1000, 1e3f}, {-1, -2, -3, -4}},
};

}  // namespace

TEST_CASE(component_by_component) {
    using Two = std::function<float(float, float)>;
    const struct { uint32_t op; const char* name; Two f; } parts[] = {
        {fp::MOV, "MOV", [](float a, float) { return a; }}, {fp::MUL, "MUL", [](float a, float b) { return a * b; }}, {fp::ADD, "ADD", [](float a, float b) { return a + b; }},
        {fp::MIN, "MIN", [](float a, float b) { return a < b ? a : b; }}, {fp::MAX, "MAX", [](float a, float b) { return a > b ? a : b; }},
        {fp::SLT, "SLT", [](float a, float b) { return a < b ? 1.0f : 0.0f; }}, {fp::SGE, "SGE", [](float a, float b) { return a >= b ? 1.0f : 0.0f; }},
        {fp::SLE, "SLE", [](float a, float b) { return a <= b ? 1.0f : 0.0f; }}, {fp::SGT, "SGT", [](float a, float b) { return a > b ? 1.0f : 0.0f; }},
        {fp::SNE, "SNE", [](float a, float b) { return a != b ? 1.0f : 0.0f; }}, {fp::SEQ, "SEQ", [](float a, float b) { return a == b ? 1.0f : 0.0f; }},
        {fp::STR, "STR", [](float, float) { return 1.0f; }}, {fp::SFL, "SFL", [](float, float) { return 0.0f; }},
        {fp::FLR, "FLR", [](float a, float) { return std::floor(a); }}, {fp::FRC, "FRC", [](float a, float) { return a - std::floor(a); }},
    };
    for (const auto& n : kNumbers) {
        const Vec4 &a = n[0], &b = n[1], &third = n[2];
        for (const auto& p : parts) CHECK_VEC_OF(p.name, op(p.op, a, b, third), each(a, b, p.f));
        CHECK_VEC_OF("MAD", op(fp::MAD, a, b, third), (Vec4{a[0] * b[0] + third[0], a[1] * b[1] + third[1], a[2] * b[2] + third[2], a[3] * b[3] + third[3]}));
        Vec4 mixed{};
        for (uint32_t i = 0; i < 4; ++i) mixed[i] = a[i] * b[i] + (1 - a[i]) * third[i];
        CHECK_VEC_OF("LRP", op(fp::LRP, a, b, third), mixed);
        CHECK_VEC_OF("DP2", op(fp::DP2, a, b), all(dot(a, b, 2)));
        CHECK_VEC_OF("DP2A", op(fp::DP2A, a, b, third), all(dot(a, b, 2) + third[0]));
        CHECK_VEC_OF("DP3", op(fp::DP3, a, b), all(dot(a, b, 3)));
        CHECK_VEC_OF("DP4", op(fp::DP4, a, b), all(dot(a, b, 4)));
        CHECK_VEC_OF("DST", op(fp::DST, a, b), (Vec4{1, a[1] * b[1], a[2], b[3]}));
        CHECK_VEC_OF("BEM", op(fp::BEM, a, b, third), (Vec4{a[0] + b[0] * third[0] + b[1] * third[1], a[1] + b[0] * third[2] + b[1] * third[3], a[0] + b[0] * third[0] + b[1] * third[1],
            a[1] + b[0] * third[2] + b[1] * third[3]}));
        CHECK_VEC_OF("DIV", op(fp::DIV, a, b), (Vec4{a[0] / b[0], a[1] / b[0], a[2] / b[0], a[3] / b[0]}));
        const float root = std::sqrt(std::fabs(b[0]));
        CHECK_VEC_OF("DIVSQ", op(fp::DIVSQ, a, b), (Vec4{a[0] / root, a[1] / root, a[2] / root, a[3] / root}));
    }
}

TEST_CASE(of_one_component) {
    for (const float x : {4.0f, 0.3f, 1000.0f}) {
        CHECK_VEC_OF("RCP", op(fp::RCP, {x, 9, 9, 9}), all(1 / x));
        CHECK_VEC_OF("RSQ", op(fp::RSQ, {-x, 9, 9, 9}), all(1 / std::sqrt(x)));
        CHECK_VEC_OF("LG2", op(fp::LG2, {x, 9, 9, 9}), all(std::log2(x)));
        CHECK_VEC_OF("SIN", op(fp::SIN, {x, 9, 9, 9}), all(std::sin(x)));
        CHECK_VEC_OF("COS", op(fp::COS, {-x, 9, 9, 9}), all(std::cos(x)));
        CHECK_VEC_OF("POW", op(fp::POW, {x, 9, 9, 9}, {1.75f, 9, 9, 9}), all(std::pow(x, 1.75f)));
    }
    CHECK_VEC(op(fp::EX2, {-1.5f, 9, 9, 9}), {0.35355339f, 0.35355339f, 0.35355339f, 0.35355339f});
    CHECK_VEC_OF("RCP of 0", op(fp::RCP, {0, 9, 9, 9}), all(kInfinity));
    CHECK_VEC_OF("RSQ of 0", op(fp::RSQ, {0, 9, 9, 9}), all(kInfinity));
    CHECK_VEC_OF("LG2 of 0", op(fp::LG2, {0, 9, 9, 9}), all(-kInfinity));
    CHECK_VEC_OF("LG2 of -1", op(fp::LG2, {-1, 9, 9, 9}), all(kNaN));
    CHECK_VEC_OF("0 to the power of 0", op(fp::POW, {0, 9, 9, 9}, {0, 9, 9, 9}), all(1));
    CHECK_VEC_OF("0 to the power of 2", op(fp::POW, {0, 9, 9, 9}, {2, 9, 9, 9}), all(0));
}

TEST_CASE(not_a_number) {
    CHECK_VEC(op(fp::MIN, {kNaN, 1, kNaN, 2}, {3, kNaN, kNaN, 2}), {3, 1, kNaN, 2});
    CHECK_VEC(op(fp::MAX, {kNaN, 1, kNaN, 2}, {3, kNaN, kNaN, 2}), {3, 1, kNaN, 2});
    CHECK_VEC(op(fp::SNE, {kNaN, 1, kNaN, 2}, {3, kNaN, kNaN, 2}), {1, 1, 1, 0});
    CHECK_VEC(op(fp::SGE, {kNaN, 1, kNaN, 2}, {3, kNaN, kNaN, 2}), {0, 0, 0, 1});
    CHECK_VEC(fragment_op([](FragmentCode& f) { f.op(fp::MOV, R(0), R(1)).sat(); }, {Vec4{kNaN, 2, -1, 0.5f}, {}, {}}), {0, 1, 0, 0.5f});
}

TEST_CASE(light_and_vectors) {
    CHECK_VEC(op(fp::LIT, {0.5f, 0.25f, 9, 2}), {1, 0.5f, 0.0625f, 1});
    CHECK_VEC(op(fp::LIT, {-0.5f, 0.25f, 9, 2}), {1, 0, 0, 1});
    CHECK_VEC(op(fp::LIF, {9, 0.5f, 9, -3}), {1, 0.5f, 0.125f, 1});
    CHECK_VEC(op(fp::LIF, {9, -0.5f, 9, -3}), {1, -0.5f, 0, 1});
    CHECK_VEC(op(fp::NRM, {3, 0, 4, 7}), {0.6f, 0, 0.8f, 0.8f});
    CHECK_VEC(op(fp::NRM, {0, 0, 0, 7}), {0, 0, 0, 0});
    CHECK_VEC(op(fp::RFL, {0, 2, 0, 0}, {1, -1, 0, 0}), {-1, -1, 0, 0});
    CHECK_VEC(op(fp::DIVSQ, {0, 3, 0, 0}, {0, 9, 9, 9}), {0, kInfinity, 0, 0});
}

TEST_CASE(derivatives) {
    FragmentCode f;
    f.op(fp::MOV, R(1), f_in(fp::TEX0));
    f.op(fp::MUL, R(1), R(1), R(1));
    f.op(fp::DDX, R(0, "xy"), R(1).sw("xyxy"));
    f.op(fp::DDY, R(0, "zw"), R(1).sw("xyxy")).end();
    FragmentRun r;
    for (uint32_t i = 0; i < 4; ++i) r.quad[i].inputs[kVaryingCoordinate] = bits(Vec4{float(i & 1), 2 + 3 * float(i >> 1), 0, 0});
    CHECK(r.run(f, true));
    CHECK_VEC(r.color(), {1, 0, 0, 21});
}

TEST_CASE(packed_numbers) {
    const auto packed = [](uint32_t what, const Vec4& v) { return bits(fragment_op([&](FragmentCode& f) { f.op(what, R(0), R(1)); }, {v, Vec4{}, Vec4{}})[0]); };
    CHECK_EQ(packed(fp::PK2, {1, -2, 9, 9}), 0xC0003C00u);
    CHECK_EQ(packed(fp::PK16, {1, 0.5f, 9, 9}), 0x8000FFFFu);
    CHECK_EQ(packed(fp::PKB, {1, 0, 0.2f, 0.4f}), 0x663300FFu);
    CHECK_EQ(packed(fp::PKB, {2, -1, 0, 1}), 0xFF0000FFu);
    CHECK_EQ(packed(fp::PK4, {1, 0, -1, -2}), 0x000180FFu);
    CHECK_EQ(packed(fp::PKG, {1, 0, 0.5f, 0.5f}), 0x80BC00FFu);                 // three of them encoded as sRGB

    // Out again, from any component of the register, and through bits that are no number.
    const auto there_and_back = [](uint32_t in, uint32_t out, const Vec4& v) {
        return fragment_op([&](FragmentCode& f) { f.op(in, R(4, "z"), R(1)); f.op(out, R(0), R(4).z()); }, {v, Vec4{}, Vec4{}});
    };
    CHECK_VEC(there_and_back(fp::PK2, fp::UP2, {1.5f, -2, 9, 9}), {1.5f, -2, 1.5f, -2});
    CHECK_VEC(there_and_back(fp::PK16, fp::UP16, {0.25f, 1, 9, 9}), {16384 / 65535.0f, 1, 16384 / 65535.0f, 1});
    CHECK_VEC(there_and_back(fp::PKB, fp::UPB, {0.2f, 0.4f, 1, 1}), {0.2f, 0.4f, 1, 1});
    CHECK_VEC(there_and_back(fp::PK4, fp::UP4, {1, -1, 0, -128 / 127.0f}), {1, -1, 0, -128 / 127.0f});
    CHECK_VEC(there_and_back(fp::PKG, fp::UPG, {1, 0, 0.21586050f, 0.2f}), {1, 0, 0.21586050f, 0.2f});
}

// What no document describes stops the translation with a text that names it, instead of a picture that is wrong somewhere.
TEST_CASE(what_is_not_known) {
    const auto error = [](const std::function<void(FragmentCode&)>& write, uint8_t texture = 0) {
        FragmentCode f;
        write(f);
        FragmentKey key;
        key.textures[2] = texture;
        FragmentSource source;
        CHECK(scan_fragment_program(f.bytes(), source, key.program));
        const Translated t = translate_fragment(key, source);
        CHECK(t.shader.spirv.empty());
        return t.error;
    };
    const auto alone = [&](uint32_t what) { return error([&](FragmentCode& f) { f.op(what, R(0), R(1), R(2), R(3)).end(); }); };
    CHECK_TEXT(alone(0x30), "fragment program: operation 48 in slot 0");
    CHECK_TEXT(alone(fp::TIMESWTEX), "fragment program: operation TIMESWTEX in slot 0");
    CHECK_TEXT(alone(fp::BEMLUM), "fragment program: operation BEMLUM in slot 0");
    CHECK_TEXT(error([](FragmentCode& f) { f.op(fp::MOV, R(0), R(1)).scale(4).end(); }), "fragment program: result scale 4 in slot 0");
    CHECK_TEXT(error([](FragmentCode& f) { f.op(fp::MOV, R(0), R(1).as(6)).end(); }), "fragment program: source precision 6 in slot 0");
    CHECK_TEXT(error([](FragmentCode& f) { f.op(fp::MOV, R(0), f_in(15)).end(); }), "fragment program: input 15 in slot 0");
    CHECK_TEXT(error([](FragmentCode& f) { f.op(fp::PK2, H(0), R(1)).end(); }), "fragment program: PK2 to a half register in slot 0");
    CHECK_TEXT(error([](FragmentCode& f) { f.op(fp::TEX, R(0), R(1)).unit(2).end(); }, kTexture3D | kTextureCompare),
        "fragment program: a depth comparison in a texture of three dimensions, unit 2");
    CHECK_TEXT(error([](FragmentCode& f) {
        f.rep(2, "after").when(NE, "x");
        f.op(fp::MOV, R(0), R(1));
        f.label("after");
        f.op(fp::MOV, R(0), R(1)).end();
    }), "fragment program: REP in slot 0 has a condition");
}

TEST_MAIN_BEGIN
RUN(component_by_component);
RUN(of_one_component);
RUN(not_a_number);
RUN(light_and_vectors);
RUN(derivatives);
RUN(packed_numbers);
RUN(what_is_not_known);
TEST_MAIN_END
