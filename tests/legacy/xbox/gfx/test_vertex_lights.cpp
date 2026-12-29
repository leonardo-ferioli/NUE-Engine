// Eight lights of three kinds on one and two sides: random scenes against the formulas of test_vertex_formulas.hpp, and small ones whose result can be worked out by hand.
#include "test_vertex_formulas.hpp"

using namespace xbox_test;
namespace gfx = nue::legacy::xbox::gfx;

namespace {

bool agrees(Random& random, const KelvinState& s, const char* name, unsigned vertices = 6) {
    Shader shader(s, name);
    for (unsigned n = 0; n < vertices; ++n) {
        const std::array<Vec4, 16> a = random_fixed_vertex(random);
        if (!same_vertex(shader.run(a), Formulas(s, a).compute())) return false;
    }
    return true;
}

// Eye space is object space, light 0 is the only one and has the kind `kind`; every colour is black until the test says otherwise.
KelvinState bare_scene(uint32_t kind) {
    KelvinState s;
    for (uint32_t n = 0; n < 4; ++n) for (const uint32_t first : {0x00u, 0x08u, 0x0Cu}) s.constants[first + n][n] = 1;
    s.constants[0x38] = {0, 0, 0, 1};
    set(s, gfx::kLightingEnable, 1);
    set(s, gfx::kLightMask, kind);
    setf(s, gfx::kMaterialAlpha, 1);
    setf(s, gfx::kLightRange, 100);
    setf(s, gfx::kLightAttenuation, {1, 0, 0});
    return s;
}
// The vertex at (0, 0, 2) facing the eye.
std::array<Vec4, 16> facing_vertex() {
    std::array<Vec4, 16> a{};
    a[0] = {0, 0, 2, 1};
    a[2] = {0, 0, -1, 0};
    a[3] = {0.5f, 0.25f, 0.125f, 0.75f};
    a[4] = {0.25f, 0.5f, 1, 0.375f};
    return a;
}

}  // namespace

// One light of each kind, on one side and on two, seen from an eye far away and from one that is near.
TEST_CASE(each_kind) {
    Random random(1000);
    for (uint32_t kind = 1; kind <= 3; ++kind) {
        for (uint32_t n = 0; n < 16; ++n) {
            KelvinState s = random_fixed_state(random);
            set(s, gfx::kLightingEnable, 1);
            set(s, gfx::kNormalize, 1);
            set(s, gfx::kLightMask, kind << 2 * random.below(8));
            set(s, gfx::kSpecularEnable, 1);
            set(s, gfx::kTwoSidedLighting, n & 1);
            set(s, gfx::kLightControl, (n >> 1 & 1) << 16 | (n >> 2 & 1) << 17 | (n >> 3 & 1));
            const bool same = agrees(random, s, ("vertex_light_" + std::to_string(kind) + "_" + std::to_string(n)).c_str());
            CHECK(same);
            if (!same) std::printf("  kind %u, case %u\n", kind, n);
        }
    }
}

// Every setting at random, with up to eight lights.
TEST_CASE(scenes_at_random) {
    Random random(2000);
    unsigned wrong = 0;
    for (unsigned n = 0; n < 200 && wrong < 3; ++n) {
        KelvinState s = random_fixed_state(random);
        set(s, gfx::kLightingEnable, 1);
        set(s, gfx::kNormalize, random.below(4) != 0);
        set(s, gfx::kLightMask, random.below(0x10000) & random.below(0x10000));
        set(s, gfx::kSpecularEnable, random.below(4) != 0);
        set(s, gfx::kTwoSidedLighting, random.coin());
        set(s, gfx::kLightControl, random.below(2) << 16 | random.below(2) << 17 | random.below(2));
        // Two bits for each of eight colours: 0 the material's, 1 and 2 the vertex's; 3 means nothing to Direct3D.
        uint32_t material = 0;
        for (uint32_t field = 0; field < 8; ++field) material |= random.below(3) << 2 * field;
        if (random.coin()) set(s, gfx::kColorMaterial, material);
        set(s, gfx::kSkinMode, random.coin() ? random.below(7) : 0);
        const bool same = agrees(random, s, n < 60 ? ("vertex_scene_" + std::to_string(n)).c_str() : nullptr, 4);
        if (!same) { ++wrong; std::printf("  scene %u\n", n); }
    }
    CHECK_EQ(wrong, 0u);
}

// The comparison is not blind: each number of the scene reaches the picture. Without its change the shader and the formulas disagree in some scene, and with it they agree.
TEST_CASE(every_number_counts) {
    Random random(3000);
    std::vector<uint32_t> registers;
    const auto list = [&](uint32_t method, uint32_t count) { for (uint32_t n = 0; n < count; ++n) registers.push_back(method + 4 * n); };
    list(gfx::kFogParameters, 2);
    list(gfx::kSceneAmbient, 3);
    list(gfx::kMaterialEmission, 3);
    list(gfx::kMaterialAlpha, 1);
    list(gfx::kSpecularParameters, 3);
    list(gfx::kBackSceneAmbient, 3);
    list(gfx::kBackMaterialEmission, 3);
    list(gfx::kBackMaterialAlpha, 1);
    list(gfx::kBackSpecularParameters, 3);
    list(gfx::kPointParameters, 4);
    list(gfx::kPointParameters + 24, 2);
    for (const uint32_t light : {0u, 3u, 7u}) {                     // infinite, local, spot
        const uint32_t at = 0x80 * light;
        list(gfx::kLightAmbient + at, 9);
        list(gfx::kBackLight + 0x40 * light, 9);
        if (light == 0) { list(gfx::kLightHalfVector, 3); list(gfx::kLightDirection, 3); continue; }
        list(gfx::kLightRange + at, 1);
        list(gfx::kLightPosition + at, 3);
        list(gfx::kLightAttenuation + at, 3);
        if (light == 7) { list(gfx::kLightSpotFalloff + at, 3); list(gfx::kLightSpotDirection + at, 4); }
    }
    const auto look = [&](const char* what, uint32_t which, auto change) {
        bool seen = false;
        for (unsigned round = 0; round < 200 && !seen; ++round) {
            KelvinState s = random_fixed_state(random);
            for (const uint32_t method : {uint32_t(gfx::kLightingEnable), uint32_t(gfx::kNormalize), uint32_t(gfx::kSpecularEnable), uint32_t(gfx::kTwoSidedLighting), uint32_t(gfx::kFogEnable),
                     uint32_t(gfx::kPointParametersEnable), uint32_t(gfx::kTextureMatrixEnable), uint32_t(gfx::kTextureMatrixEnable) + 12}) set(s, method, 1);
            set(s, gfx::kFogMode, 0x2601);
            set(s, gfx::kFogSource, 2);
            set(s, gfx::kLightMask, 1u << 0 | 2u << 6 | 3u << 14);
            set(s, gfx::kLightControl, random.below(2) << 16 | random.below(2));
            set(s, gfx::kSkinMode, round & 1 ? 6 : 0);
            set(s, gfx::kColorMaterial, random.coin() ? 1u << 2 | 1u << 10 : 0);                      // the emission is read when the vertex has a part in the start
            for (uint32_t n = 0; n < 4; ++n) { set(s, gfx::kTexGen + 4 * n, 0x2400); set(s, gfx::kTexGen + 0x30 + 4 * n, 0x2401); }
            KelvinState t = s;
            change(t);
            const std::array<Vec4, 16> a = random_fixed_vertex(random);
            const FixedVertex changed = Formulas(t, a).compute();
            seen = !same_vertex(Shader(s).run(a), changed, false);
            CHECK(same_vertex(Shader(t).run(a), changed));
        }
        CHECK(seen);
        if (!seen) std::printf("  %s %x\n", what, which);
    };
    for (const uint32_t method : registers) look("method", method, [&](KelvinState& t) { setf(t, method, t.getf(method) * 1.5f + 0.1f); });
    // The rows of the matrices: composite, four modelviews with their inverses, eye, fog plane, viewport, and the planes and the matrix of the first and the last stage.
    std::vector<uint32_t> rows = {0, 1, 2, 3, 0x38, 0x39, 0x3B};
    for (uint32_t n = 0; n < 4; ++n) for (uint32_t k = 0; k < 7; ++k) rows.push_back(8 + 8 * n + k);
    for (uint32_t k = 0; k < 8; ++k) { rows.push_back(0x40 + k); rows.push_back(0x58 + k); }
    for (const uint32_t row : rows) look("row", row, [&](KelvinState& t) { t.constants[row][1] = t.constants[row][1] * 1.5f + 0.1f; });
}

TEST_CASE(infinite_light) {
    KelvinState s = bare_scene(1);
    setf(s, gfx::kSceneAmbient, {0.125f, 0.125f, 0.125f});
    setf(s, gfx::kLightAmbient, {0, 0, 0.25f});
    setf(s, gfx::kLightDiffuse, {0.5f, 0.25f, 0});
    setf(s, gfx::kLightDirection, {0, 0, -3});                      // its length does not matter
    CHECK(agree(Shader(s).run(facing_vertex()).out.at(0), {0.625f, 0.375f, 0.375f, 1}));
    setf(s, gfx::kLightDirection, {0, 3, -4});                      // aslant: 4/5 of the light
    CHECK(agree(Shader(s).run(facing_vertex()).out.at(0), {0.525f, 0.325f, 0.375f, 1}));
    setf(s, gfx::kLightDirection, {0, 0, 1});                       // from behind: only what is ambient
    CHECK(agree(Shader(s).run(facing_vertex()).out.at(0), {0.125f, 0.125f, 0.375f, 1}));

    // The other side is lit then, with colours of its own.
    set(s, gfx::kTwoSidedLighting, 1);
    setf(s, gfx::kBackMaterialAlpha, 0.5f);
    setf(s, gfx::kBackSceneAmbient, {0, 0.25f, 0});
    setf(s, gfx::kBackLight + 12, {1, 0.5f, 0.75f});
    const Ran both = Shader(s).run(facing_vertex());
    CHECK(agree(both.out.at(0), {0.125f, 0.125f, 0.375f, 1}));
    CHECK(agree(both.out.at(2), {1, 0.75f, 0.75f, 0.5f}));
}

// 1 / (constant + linear d + square d^2) up to the range, which counts as inside. At the light itself only a black light gives nothing.
TEST_CASE(local_light) {
    KelvinState s = bare_scene(2);
    setf(s, gfx::kLightDiffuse, {0.75f, 0.5f, 0});
    setf(s, gfx::kLightPosition, {0, 0, -2});                       // 4 away
    const auto light = [&](float constant, float linear, float square, float range) {
        setf(s, gfx::kLightAttenuation, {constant, linear, square});
        setf(s, gfx::kLightRange, range);
        return Shader(s).run(facing_vertex()).out.at(0);
    };
    CHECK(agree(light(1, 0, 0, 100), {0.75f, 0.5f, 0, 1}));
    CHECK(agree(light(0, 0.5f, 0, 100), {0.375f, 0.25f, 0, 1}));
    CHECK(agree(light(0, 0, 0.25f, 100), {0.1875f, 0.125f, 0, 1}));
    CHECK(agree(light(1, 0, 0, 4), {0.75f, 0.5f, 0, 1}));
    CHECK(agree(light(1, 0, 0, 3.999f), {0, 0, 0, 1}));
    setf(s, gfx::kLightPosition, {0, 0, 2});                        // where the vertex is: no direction, so no diffuse light, but an ambient one without end
    setf(s, gfx::kLightAmbient, {0, 0.001f, 0});
    CHECK(agree(light(0, 1, 0, 100), {0, 1, 0, 1}));
}

// (x + L) / (M x + N) with x = the cosine to the axis plus the fourth number of the direction: all of the light from 1 on, none from 0 down.
TEST_CASE(spot_light) {
    KelvinState s = bare_scene(3);
    setf(s, gfx::kLightDiffuse, {1, 1, 1});
    setf(s, gfx::kLightPosition, {0, 0, -2});
    const auto light = [&](float along, float added, std::initializer_list<float> falloff) {
        setf(s, gfx::kLightSpotDirection, {0, 0, -along, added});   // towards the light, as the vertex sees it
        setf(s, gfx::kLightSpotFalloff, falloff);
        return Shader(s).run(facing_vertex()).out.at(0)[0];
    };
    CHECK_NEAR(light(1, 0, {0, 0, 1}), 1, 1e-6);
    CHECK_NEAR(light(0.5f, 0, {0, 0, 1}), 0.5, 1e-6);
    CHECK_NEAR(light(2, -1.75f, {0, 0, 1}), 0.25, 1e-6);
    CHECK_NEAR(light(2, -1.75f, {0, -2, 1}), 0.5, 1e-6);            // 0.25 / (1 - 0.5)
    CHECK_NEAR(light(2, -2, {0.5f, 0, 1}), 0, 0);                   // outside, whatever the falloff says
    CHECK_NEAR(light(2, -1, {-3, 0, 1}), 1, 0);                     // inside the inner cone
    CHECK_NEAR(light(1, -0.5f, {-0.5f, 0, 1}), 0, 0);
    CHECK_NEAR(light(1, -0.5f, {0, -2, 1}), 1, 0);                  // divided by 0
}

// The highlight has the same form, with 10000 as its end, and goes into the first colour or beside it.
TEST_CASE(highlight) {
    KelvinState s = bare_scene(1);
    set(s, gfx::kSpecularEnable, 1);
    set(s, gfx::kLightControl, 1);                                  // beside it
    setf(s, gfx::kLightDirection, {0, 0, -1});
    setf(s, gfx::kLightHalfVector, {0, 0, -0.5f});                  // N.H = 0.5
    setf(s, gfx::kLightSpecular, {1, 0.5f, 0.25f});
    const auto shine = [&](std::initializer_list<float> curve) { setf(s, gfx::kSpecularParameters, curve); return Shader(s).run(facing_vertex()).out; };
    CHECK(agree(shine({0, 0, 1}).at(1), {0.5f, 0.25f, 0.125f, 1}));
    CHECK(agree(shine({-0.25f, -1, 1}).at(1), {0.5f, 0.25f, 0.125f, 1}));                             // 0.25 / 0.5
    CHECK(agree(shine({-0.5f, 0, 1}).at(1), {0, 0, 0, 1}));
    CHECK(agree(shine({0, -4, 1}).at(1), {0, 0, 0, 1}));                                              // a divisor below 0
    setf(s, gfx::kLightSpecular, {0.00005f, 0.000025f, 0});
    CHECK(agree(shine({0, -2, 1}).at(1), {0.5f, 0.25f, 0, 1}));                                       // a divisor of 0

    setf(s, gfx::kLightSpecular, {1, 0.5f, 0.25f});
    setf(s, gfx::kSceneAmbient, {0.125f, 0.125f, 0.125f});
    set(s, gfx::kLightControl, 0);                                  // into it: the second colour is the vertex's
    const auto joined = shine({0, 0, 1});
    CHECK(agree(joined.at(0), {0.625f, 0.375f, 0.25f, 1}));
    CHECK(agree(joined.at(1), {0.25f, 0.5f, 1, 1}));
    setf(s, gfx::kLightDirection, {0, 0, 1});                       // a light behind the surface has no highlight on it
    CHECK(agree(shine({0, 0, 1}).at(0), {0.125f, 0.125f, 0.125f, 1}));

    // An eye that is near: the vertex lies straight in front of it, and so does the light, so N.H is 1.
    set(s, gfx::kLightControl, 1 | 1 << 16);
    setf(s, gfx::kLightDirection, {0, 0, -1});
    CHECK(agree(shine({0, 0, 1}).at(1), {1, 0.5f, 0.25f, 1}));
}

// Colours of the vertex in the place of the material's. The front reads bits 0 to 7, the back bits 8 to 15, both the same two colours.
TEST_CASE(color_material) {
    KelvinState s = bare_scene(1);
    setf(s, gfx::kLightDirection, {0, 0, -1});
    setf(s, gfx::kLightAmbient, {0.5f, 0.5f, 0.5f});
    setf(s, gfx::kLightDiffuse, {0.5f, 0.5f, 0.5f});
    setf(s, gfx::kSceneAmbient, {0.0625f, 0, 0});
    setf(s, gfx::kMaterialEmission, {0.5f, 0.5f, 0.5f});
    const auto with = [&](uint32_t emission, uint32_t ambient, uint32_t diffuse) { set(s, gfx::kColorMaterial, emission | ambient << 2 | diffuse << 4); return Shader(s).run(facing_vertex()).out.at(0); };
    CHECK(agree(with(0, 0, 0), {1, 1, 1, 1}));
    setf(s, gfx::kLightAmbient, {0, 0, 0});
    CHECK(agree(with(0, 0, 1), {0.0625f + 0.25f, 0.125f, 0.0625f, 0.75f}));                           // half of v3, and its alpha
    CHECK(agree(with(0, 0, 2), {0.0625f + 0.125f, 0.25f, 0.5f, 0.375f}));
    setf(s, gfx::kLightDiffuse, {0, 0, 0});
    CHECK(agree(with(1, 0, 0), {0.0625f + 0.25f, 0.125f, 0.0625f, 1}));
    CHECK(agree(with(0, 2, 0), {0.0625f + 0.125f, 0.25f, 0.5f, 1}));
    CHECK(agree(with(1, 2, 0), {0.5f + 0.125f, 0.25f + 0.25f, 0.125f + 0.5f, 1}));                    // the scene's row is not read then
    setf(s, gfx::kLightAmbient, {0.5f, 0.5f, 0.5f});
    CHECK(agree(with(0, 1, 0), {0.0625f + 0.25f + 0.25f, 0.125f + 0.125f, 0.0625f + 0.0625f, 1}));
}

TEST_MAIN_BEGIN
    RUN(each_kind);
    RUN(scenes_at_random);
    RUN(every_number_counts);
    RUN(infinite_light);
    RUN(local_light);
    RUN(spot_light);
    RUN(highlight);
    RUN(color_material);
TEST_MAIN_END
