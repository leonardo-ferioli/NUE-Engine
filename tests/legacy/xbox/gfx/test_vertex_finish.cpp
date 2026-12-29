// What stands at the end of every vertex shader: from the console's pixels and depth to the clip space of Direct3D 11, colours, the fog factor of each mode, the size of a
// point. A program passes the values of a vertex to its outputs, so each case says what the chip would have had in them.
#include "test_vertex_words.hpp"

using namespace xbox_test;
namespace gfx = nue::legacy::xbox::gfx;

namespace {

// Position from v0, first and second colours from v3 and v4, fog from v5.x, point size from v6.x, back colours from v7 and v8.
Program pass_through() {
    Program p;
    for (const uint32_t n : {0u, 3u, 4u, 5u, 6u, 7u, 8u}) p.push_back(Slot().mac(Mac::Mov, v(n)).to_o(n, n == 5 || n == 6 ? "x" : "xyzw"));
    p.back().last();
    return p;
}
std::array<Vec4, 16> vertex_at(const Vec4& position) { std::array<Vec4, 16> a{}; a[0] = position; return a; }

}  // namespace

// Pixels with y down and a depth in units of the depth buffer become -1 to 1 with y up and 0 to 1, all of it times w.
TEST_CASE(clip_space) {
    KelvinState s = state_with(pass_through());
    Shader shader(s, "vertex_finish", 0xFFFF, {640, 480, 65535.0f});
    const auto run = [&](const Vec4& p) { return shader.run(vertex_at(p)).position; };
    CHECK(agree(run({0, 0, 0, 1}), {-1, 1, 0, 1}));
    CHECK(agree(run({640, 480, 65535, 1}), {1, -1, 1, 1}));
    CHECK(agree(run({320, 240, 32767.5f, 4}), {0, 0, 2, 4}));
    CHECK(agree(run({160, 360, 16383.75f, 0.5f}), {-0.25f, -0.25f, 0.125f, 0.5f}));
    // 1/16 of a pixel, towards zero
    CHECK(agree(run({160.124f, 360.0624f, 0, 1}), {(160.0625f * 2 / 640) - 1, 1 - (360.0f * 2 / 480), 0, 1}));
    CHECK(agree(run({-0.0624f, -16.99f, 0, 1}), {-1, 1 + 16.9375f * 2 / 480, 0, 1}));
    // w stays away from 0 and from infinity, on its side of 0
    CHECK(agree(run({320, 240, 0, 0})[3], 0x1p-64f));
    CHECK(agree(run({320, 240, 0, -0.0f})[3], 0x1p-64f));
    CHECK(agree(run({320, 240, 0, 1e-30f})[3], 0x1p-64f));
    CHECK(agree(run({320, 240, 0, -1e-30f})[3], -0x1p-64f));
    CHECK(agree(run({320, 240, 0, kInf})[3], 0x1p64f));
    CHECK(agree(run({320, 240, 0, -kInf})[3], -0x1p64f));
    CHECK(agree(run({320, 240, 0, -3})[3], -3));
    CHECK(run({320, 240, 0, kNaN})[3] < 0);                         // the console draws nothing: neither does a renderer behind the eye
    CHECK(agree(run({0, 0, 65535, 0}), {-0x1p-64f, 0x1p-64f, 0x1p-64f, 0x1p-64f}));
}

TEST_CASE(colors) {
    KelvinState s = state_with(pass_through());
    std::array<Vec4, 16> a = vertex_at({0, 0, 0, 1});
    a[3] = {0.25f, 1.5f, -2, kNaN};
    a[4] = {0.5f, kInf, -kInf, 0.75f};
    a[7] = {kNaN, 0.125f, 1, 7};
    a[8] = {-1, 0.5f, 0.75f, 0.5f};
    {
        const Ran ran = Shader(s).run(a);                           // no specular: a black one
        CHECK(ran.out.at(0) == (Vec4{0.25f, 1, 0, 1}));
        CHECK(ran.out.at(1) == (Vec4{0, 0, 0, 1}));
        CHECK(ran.out.at(2) == (Vec4{1, 0.125f, 1, 1}));
        CHECK(ran.out.at(3) == (Vec4{0, 0, 0, 1}));
    }
    set(s, gfx::kSpecularEnable, 1);
    {
        const Ran ran = Shader(s, "vertex_specular").run(a);
        CHECK(ran.out.at(1) == (Vec4{0.5f, 1, 0, 1}));              // its alpha is 1 as long as nothing asks for it
        CHECK(ran.out.at(3) == (Vec4{0, 0.5f, 0.75f, 1}));
    }
    set(s, gfx::kLightControl, 1u << 17);
    {
        const Ran ran = Shader(s, "vertex_specular_alpha").run(a);
        CHECK(ran.out.at(1) == (Vec4{0.5f, 1, 0, 0.75f}));
        CHECK(ran.out.at(3) == (Vec4{0, 0.5f, 0.75f, 0.5f}));
    }
}

// The formulas, with Direct3D's bias of 1.5 for the exponential modes and with 1.375, for which the console showed 64, 180 and 95 of 255 at a scaled distance of 0.
TEST_CASE(fog_modes) {
    const struct Mode { const char* name; uint32_t number; } modes[] = {{"linear", 0x2601}, {"exp", 0x800}, {"exp2", 0x801}, {"exp_abs", 0x802}, {"exp2_abs", 0x803}, {"linear_abs", 0x804}};
    for (const Mode& m : modes) {
        KelvinState s = state_with(pass_through());
        set(s, gfx::kFogEnable, 1);
        set(s, gfx::kFogMode, m.number);
        set(s, gfx::kFogSource, 3);                                 // means nothing to a program
        const bool linear = m.number == 0x2601 || m.number == 0x804, square = m.number == 0x801 || m.number == 0x803;
        const auto factor = [&](float bias, float multiplier, float distance, const char* name = nullptr) {
            setf(s, gfx::kFogParameters, {bias, multiplier, 0});
            std::array<Vec4, 16> a = vertex_at({0, 0, 0, 1});
            a[5][0] = distance;
            const Vec4 out = Shader(s, name).run(a).out.at(4);
            CHECK(agree(out[1], distance));                         // the distance goes along
            CHECK(!std::isnan(out[0]) && !std::isinf(out[0]));
            return std::min(std::max(out[0], 0.0f), 1.0f);
        };
        // Direct3D: from 10 to 60 for the linear modes, a density of 0.02 for the others
        const float bias = linear ? 1 + 60.0f / 50 : 1.5f, density = 0.02f;
        const float multiplier = linear ? -1.0f / 50 : square ? -density / (2 * std::sqrt(std::log(256.0f))) : -density / (2 * std::log(256.0f));
        const std::string file = std::string("vertex_fog_") + m.name;
        for (const float distance : {0.0f, 7.0f, 10.0f, 25.0f, 59.0f, 200.0f}) {
            const float scaled = density * distance, left = (60 - distance) / 50;
            const float expected = m.number == 0x2601 ? left : linear ? std::fabs(left) : std::exp(square ? -scaled * scaled : -scaled);
            CHECK_NEAR(factor(bias, multiplier, distance, file.c_str()), std::min(std::max(expected, 0.0f), 1.0f), 1e-4);
        }
        const float at_zero = linear ? 95.0f : square ? 180.0f : 64.0f;
        CHECK_NEAR(factor(1.375f, 0, 0) * 255, at_zero, 1.0);
        // What the console does with distances that are not finite: 1 in the linear modes and in the plain exponential one, 0 in the others; with a multiplier of 0 the
        // exponential modes do not see the infinity.
        const float beyond = linear || m.number == 0x800 ? 1.0f : 0.0f;
        for (const float distance : {kInf, -kInf, kNaN}) CHECK_NEAR(factor(1.375f, 1, distance), beyond, 0);
        CHECK_NEAR(factor(1.375f, 0, kInf) * 255, linear ? 255.0f : at_zero, 1.0);
        CHECK_NEAR(factor(1.375f, 0, kNaN), beyond, 0);
    }
    KelvinState off = state_with(pass_through());
    CHECK(Shader(off).run(vertex_at({0, 0, 0, 1})).out.at(4) == (Vec4{1, 0, 0, 1}));
}

// The fog output takes one component: the first one that the mask names.
TEST_CASE(fog_output) {
    const struct { const char* mask; float expected; } cases[] = {{"xyzw", 1}, {"y", 2}, {"zw", 3}, {"w", 4}};
    for (const auto& one : cases) {
        KelvinState s = state_with({Slot().mac(Mac::Mov, v(1)).to_o(5, one.mask).last()});
        set(s, gfx::kFogEnable, 1);
        set(s, gfx::kFogMode, 0x2601);
        setf(s, gfx::kFogParameters, {1, 0.125f, 0});
        std::array<Vec4, 16> a{};
        a[1] = {1, 2, 3, 4};
        CHECK(agree(Shader(s).run(a).out.at(4), {one.expected / 8, one.expected, 0, 1}));
    }
}

TEST_CASE(point_size) {
    KelvinState s = state_with(pass_through());
    std::array<Vec4, 16> a = vertex_at({0, 0, 0, 1});
    a[6][0] = 21;
    CHECK(agree(Shader(s).run(a).point_size, 1));                   // nothing was set
    set(s, gfx::kPointSize, 36);                                    // in eighths of a pixel
    CHECK(agree(Shader(s).run(a).point_size, 4.5f));
    set(s, gfx::kPointParametersEnable, 1);                         // the program's own
    CHECK(agree(Shader(s, "vertex_point_size").run(a).point_size, 21));
}

TEST_MAIN_BEGIN
    RUN(clip_space);
    RUN(colors);
    RUN(fog_modes);
    RUN(fog_output);
    RUN(point_size);
TEST_MAIN_END
