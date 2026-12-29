// Zeros, infinities and values that are not numbers in the vertex unit, as they were measured on the console by nxdk_pgraph_tests (MIT, docs/THIRD_PARTY_XBOX.md; the facts
// are those of its vertex_shader_exceptional_value_tests). Here the interpreter that the other tests compare with is not the console, so the expected values are written out.
#include "test_vertex_words.hpp"

using namespace xbox_test;

namespace {

constexpr float kMax = std::numeric_limits<float>::max(), kSmall = 1.17549435e-38f, k2to64 = 0x1p64f, k2toMinus64 = 0x1p-64f;

struct Case { float a, b, c, result; };
struct MacCases { const char* name; Mac op; std::vector<Case> cases; };

// The sign of a zero counts here.
bool exactly(float a, float b, float relative) { return agree(a, b, relative) && (std::isnan(a) || std::signbit(a) == std::signbit(b)); }

}  // namespace

TEST_CASE(mac_with_exceptional_values) {
    const std::vector<MacCases> all = {
        {"mul", Mac::Mul, {{0, kInf, 0, 0}, {kInf, 0, 0, 0}, {0, kNaN, 0, 0}, {-0.0f, 1.5f, 0, 0}, {-0.0f, -kInf, 0, 0}, {kInf, 2, 0, kInf}, {kInf, -2, 0, -kInf}, {-kInf, -kInf, 0, kInf}, {kNaN, 2, 0, kNaN},
            {kNaN, kInf, 0, kNaN}, {1.5f, -4, 0, -6}}},
        {"add", Mac::Add, {{kInf, -kInf, 0, kNaN}, {kInf, 5, 0, kInf}, {-kInf, -kInf, 0, -kInf}, {kNaN, 1, 0, kNaN}, {kMax, -kMax, 0, 0}, {0, -0.0f, 0, 0}}},
        {"mad", Mac::Mad, {{0, kInf, 1.5f, 1.5f}, {kNaN, 0, -3, -3}, {1, kInf, -kInf, kNaN}, {kMax, 1, 0, kMax}, {2, 3, kInf, kInf}}},
        {"min", Mac::Min, {{kNaN, 1.5f, 0, 1.5f}, {1.5f, kNaN, 0, 1.5f}, {1.5f, -kNaN, 0, -kNaN}, {0, -0.0f, 0, -0.0f}, {-0.0f, 0, 0, -0.0f}, {-kInf, -kMax, 0, -kInf}, {kInf, kMax, 0, kMax}}},
        {"max", Mac::Max, {{kNaN, 1.5f, 0, kNaN}, {1.5f, kNaN, 0, kNaN}, {1.5f, -kNaN, 0, 1.5f}, {0, -0.0f, 0, 0}, {-0.0f, 0, 0, 0}, {-kInf, -kMax, 0, -kMax}, {kInf, kMax, 0, kInf}}},
        {"slt", Mac::Slt, {{-0.0f, 0, 0, 1}, {0, -0.0f, 0, 0}, {0, 0, 0, 0}, {1, kNaN, 0, 1}, {kInf, kNaN, 0, 1}, {kNaN, kNaN, 0, 0}, {-kNaN, -kInf, 0, 1}, {-1, -2, 0, 0}, {-2, -1, 0, 1}, {-1, 1, 0, 1}}},
        {"sge", Mac::Sge, {{-0.0f, 0, 0, 0}, {0, -0.0f, 0, 1}, {0, 0, 0, 1}, {kNaN, kNaN, 0, 1}, {kNaN, kInf, 0, 1}, {1, kNaN, 0, 0}, {-kInf, -kNaN, 0, 1}, {-1, -2, 0, 1}, {3, 3, 0, 1}}},
    };
    for (const MacCases& m : all) {
        // The three operands come from three places, because a slot names one input and one constant.
        KelvinState s = state_with({Slot().mac(Mac::Mov, v(2)).to_r(2, "xyzw"), Slot().mac(Mac::Mov, v(3)).to_r(3, "xyzw"), Slot().mac(m.op, v(1), r(2), r(3)).to_o(9, "xyzw").last()});
        Shader shader(s, (std::string("vertex_exceptional_") + m.name).c_str());
        for (const Case& one : m.cases) {
            std::array<Vec4, 16> a{};
            a[1].fill(one.a);
            a[2].fill(one.b);
            a[3].fill(one.c);
            const Vec4 result = shader.run(a).out.at(5);
            const bool same = exactly(result[0], one.result, 0) && exactly(result[3], one.result, 0);
            CHECK(same);
            if (!same) std::printf("    %s %g %g %g: %g, not %g\n", m.name, double(one.a), double(one.b), double(one.c), double(result[0]), double(one.result));
        }
    }
}

// Products inside a sum obey the same rule, infinities stay, and DPH adds the last component as it is.
TEST_CASE(dot_products_with_exceptional_values) {
    KelvinState s = state_with({Slot().mac(Mac::Mov, v(2)).to_r(2, "xyzw"), Slot().mac(Mac::Dp3, v(1), r(2)).to_o(9, "x"), Slot().mac(Mac::Dph, v(1), r(2)).to_o(9, "y"), Slot().mac(Mac::Dp4, v(1), r(2)).to_o(9, "z"),
        Slot().mac(Mac::Dst, v(1), r(2)).to_o(10, "xyzw").last()});
    Shader shader(s, "vertex_exceptional_dots");
    const auto run = [&](const Vec4& a, const Vec4& b) { std::array<Vec4, 16> in{}; in[1] = a; in[2] = b; return shader.run(in).out; };
    CHECK(agree(run({0, 2, 3, 0}, {kInf, 5, 7, kNaN}).at(5), {31, kNaN, 31, 1}));
    CHECK(agree(run({1, 2, 3, 4}, {kInf, 5, 7, 6}).at(5), {kInf, kInf, kInf, 1}));
    CHECK(agree(run({1, 1, 0, 0}, {kInf, -kInf, kNaN, 0}).at(5), {kNaN, kNaN, kNaN, 1}));
    CHECK(agree(run({0, 0, 9, 9}, {8, kInf, 8, kInf}).at(6), {1, 0, 9, kInf}));
}

TEST_CASE(scalars_with_exceptional_values) {
    struct One { float x; Vec4 result; };
    const auto all = [](float f) { return Vec4{f, f, f, f}; };
    const auto check = [](const char* name, Ilu op, const std::vector<One>& cases) {
        KelvinState s = state_with({Slot().ilu(op, v(1).s("x")).to_o(9, "xyzw", true).last()});
        Shader shader(s, (std::string("vertex_exceptional_") + name).c_str());
        for (const One& one : cases) {
            std::array<Vec4, 16> a{};
            a[1] = {one.x, 7, 7, 7};                                // the others do not matter
            const Vec4 result = shader.run(a).out.at(5);
            bool same = true;
            for (uint32_t n = 0; n < 4; ++n) same = same && exactly(result[n], one.result[n], 1e-6f);
            CHECK(same);
            if (!same) { std::printf("    %s %g\n", name, double(one.x)); print("shader", result); print("console", one.result); }
        }
    };
    check("rcp", Ilu::Rcp, {{0, all(kInf)}, {-0.0f, all(-kInf)}, {kInf, all(0)}, {-kInf, all(-0.0f)}, {kNaN, all(kNaN)}, {-kSmall / 2, all(-kInf)}, {4, all(0.25f)}, {kSmall, all(0x1p126f)}});
    check("rcc", Ilu::Rcc, {{0, all(k2to64)}, {-0.0f, all(-k2to64)}, {kInf, all(k2toMinus64)}, {-kInf, all(-k2toMinus64)}, {1e-30f, all(k2to64)}, {-1e30f, all(-k2toMinus64)}, {kNaN, all(kNaN)}, {-8, all(-0.125f)}});
    check("rsq", Ilu::Rsq, {{0, all(kInf)}, {-0.0f, all(kInf)}, {kInf, all(0)}, {-kInf, all(0)}, {kNaN, all(kNaN)}, {-4, all(0.5f)}, {kSmall, all(0x1p63f)}});
    check("exp", Ilu::Exp, {{kInf, {kInf, 0, kInf, 1}}, {-kInf, {0, 0, 0, 1}}, {kNaN, {kInf, kNaN, kNaN, 1}}, {-1.5f, {0.25f, 0.5f, 0.35355339f, 1}}, {3, {8, 0, 8, 1}}});
    check("log", Ilu::Log, {{0, {-kInf, 1, -kInf, 1}}, {-0.0f, {-kInf, 1, -kInf, 1}}, {kInf, {kInf, 1, kInf, 1}}, {-kInf, {kInf, 1, kInf, 1}}, {kNaN, {kNaN, kNaN, kNaN, 1}}, {0.375f, {-2, 1.5f, -1.4150375f, 1}},
        {-10, {3, 1.25f, 3.3219281f, 1}}, {1e-3f, {-10, 1.024f, -9.9657843f, 1}}});
}

// LIT: (N.L, N.H, any, power). A power of 0 gives 1 for every N.H; an N.H of 0 or less gives nothing for a power above 0, and everything for one below.
TEST_CASE(lit_with_exceptional_values) {
    struct One { Vec4 in; float diffuse, specular; };
    const One cases[] = {
        {{0.5f, 0.5f, 9, 2}, 0.5f, 0.25f}, {{-0.5f, 0.5f, 9, 2}, 0, 0}, {{0, 0.5f, 9, 2}, 0, 0}, {{kNaN, 0.5f, 9, 2}, kNaN, 0.25f}, {{-kNaN, 0.5f, 9, 2}, 0, 0}, {{kInf, 0.5f, 9, 2}, kInf, 0.25f},
        {{1, 0, 9, 0}, 1, 1}, {{1, -3, 9, 0}, 1, 1}, {{1, kNaN, 9, 0}, 1, 1}, {{1, 0, 9, 5}, 1, 0}, {{1, -3, 9, 5}, 1, 0}, {{1, 0, 9, -5}, 1, kInf}, {{1, -3, 9, -5}, 1, kInf}, {{1, kNaN, 9, 5}, 1, kNaN},
        {{1, kInf, 9, 5}, 1, kInf}, {{1, kInf, 9, -5}, 1, 0}, {{1, 0.5f, 9, kNaN}, 1, kNaN}, {{1, 2, 9, -3}, 1, 0.125f}, {{1, 1, 9, 1000}, 1, 1}, {{1, 0.5f, 9, 1000}, 1, 2.9469e-39f},
        {{1, 2, 9, 1000}, 1, 3.3936e38f},
    };
    KelvinState s = state_with({Slot().ilu(Ilu::Lit, v(1)).to_o(9, "xyzw", true).last()});
    Shader shader(s, "vertex_exceptional_lit");
    for (const One& one : cases) {
        std::array<Vec4, 16> a{};
        a[1] = one.in;
        const Vec4 result = shader.run(a).out.at(5), console{1, one.diffuse, one.specular, 1};
        const bool same = agree(result, console, 2e-4f);
        CHECK(same);
        if (!same) { print("of", one.in); print("shader", result); print("console", console); }
    }
}

// Nothing of a register that was never written: temporaries are 0, outputs 0, 0, 0, 1.
TEST_CASE(registers_never_written) {
    KelvinState s = state_with({Slot().mac(Mac::Mov, r(4)).to_o(9, "xyzw"), Slot().mac(Mac::Mov, r(12)).to_o(10, "xyzw"), Slot().mac(Mac::Mov, v(1)).to_o(11, "y").last()});
    Shader shader(s, "vertex_unwritten");
    std::array<Vec4, 16> a{};
    a[1] = {5, 6, 7, 8};
    const Ran ran = shader.run(a);
    CHECK(ran.out.at(5) == (Vec4{0, 0, 0, 0}));
    CHECK(ran.out.at(6) == (Vec4{0, 0, 0, 1}));
    CHECK(ran.out.at(7) == (Vec4{0, 6, 0, 1}));
    CHECK(ran.out.at(8) == (Vec4{0, 0, 0, 1}));
}

TEST_MAIN_BEGIN
    RUN(mac_with_exceptional_values);
    RUN(dot_products_with_exceptional_values);
    RUN(scalars_with_exceptional_values);
    RUN(lit_with_exceptional_values);
    RUN(registers_never_written);
TEST_MAIN_END
