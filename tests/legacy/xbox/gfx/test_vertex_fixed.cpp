// The fixed function as shaders, against the formulas of test_vertex_formulas.hpp: matrices and skinning, texture coordinates, fog distances, point sizes, colours without
// light; and what makes a shader another one. Colours, coordinates and factors agree to 1/1000, positions to the 1/16 pixel that the chip knows.
#include "test_vertex_formulas.hpp"
#include "vertex/flags.hpp"

using namespace xbox_test;
namespace gfx = nue::legacy::xbox::gfx;
namespace vtx = nue::legacy::xbox::gfx::vtx;

namespace {

// Several vertices through the shader of a state.
bool agrees(Random& random, const KelvinState& s, const char* name, unsigned vertices = 6) {
    Shader shader(s, name);
    for (unsigned n = 0; n < vertices; ++n) {
        const std::array<Vec4, 16> a = random_fixed_vertex(random);
        if (!same_vertex(shader.run(a), Formulas(s, a).compute())) return false;
    }
    return true;
}
std::string numbered(const char* what, unsigned n) { return std::string(what) + std::to_string(n); }

}  // namespace

// The shaders read matrices and vectors in the rows where the front end puts what the methods bring.
TEST_CASE(rows_and_methods) {
    CHECK_EQ(gfx::constant_of_method(gfx::kComposite), 0);
    for (uint32_t n = 0; n < 4; ++n) {
        CHECK_EQ(gfx::constant_of_method(gfx::kModelView + 0x40 * n), int(4 * (vtx::kConstantModelView + 8 * n)));
        CHECK_EQ(gfx::constant_of_method(gfx::kInverseModelView + 0x40 * n), int(4 * (vtx::kConstantModelView + 8 * n + 4)));
        CHECK_EQ(gfx::constant_of_method(gfx::kTexGenPlane + 0x40 * n), int(4 * (vtx::kConstantTexGen + 8 * n)));
        CHECK_EQ(gfx::constant_of_method(gfx::kTextureMatrix + 0x40 * n), int(4 * (vtx::kConstantTexGen + 8 * n + 4)));
    }
    CHECK_EQ(gfx::constant_of_method(gfx::kEyePosition), int(4 * vtx::kConstantEyePosition));
    CHECK_EQ(gfx::constant_of_method(gfx::kFogPlane), int(4 * vtx::kConstantFogPlane));
    CHECK_EQ(gfx::constant_of_method(gfx::kViewportOffset), int(4 * vtx::kConstantViewportOffset));
}

TEST_CASE(skinning) {
    Random random(100);
    for (uint32_t mode = 0; mode <= 6; ++mode) {
        for (unsigned round = 0; round < 5; ++round) {
            KelvinState s = random_fixed_state(random);
            set(s, gfx::kSkinMode, mode);
            // Something that shows the eye position and the normal beside the pixel.
            for (uint32_t n = 0; n < 4; ++n) set(s, gfx::kTexGen + 4 * n, 0x2400);
            for (uint32_t n = 0; n < 3; ++n) set(s, gfx::kTexGen + 0x10 + 4 * n, 0x8511);
            set(s, gfx::kNormalize, round & 1);
            const bool same = agrees(random, s, numbered("vertex_skin_", mode).c_str());
            CHECK(same);
            if (!same) std::printf("  skin mode %u\n", mode);
        }
    }
}

// With no skinning the composite matrix takes the vertex as it is; its w is kept from 0, and what lies on the plane of the eye goes far away, not to NaN.
TEST_CASE(plane_of_the_eye) {
    Random random(4);
    KelvinState s = random_fixed_state(random);
    s.constants[0] = {1, 0, 0, 0};
    s.constants[1] = {0, 1, 0, 0};
    s.constants[2] = {0, 0, 1, 0};
    s.constants[3] = {0, 0, 1, 0};
    s.constants[0x3B] = {};
    std::array<Vec4, 16> a{};
    a[0] = {0, 0, 0, 1};
    const Ran on_the_eye = Shader(s).run(a);
    CHECK(agree(on_the_eye.position, {-0x1p-64f, 0x1p-64f, 0, 0x1p-64f}));
    a[0] = {3, 4, -2, 1};
    const Ran behind = Shader(s).run(a);
    CHECK(agree(behind.position, {(-1.5f * 2 / 640 - 1) * -2, (1 + 2.0f * 2 / 480) * -2, -2 / 16777215.0f, -2}));
}

TEST_CASE(texture_coordinates) {
    Random random(200);
    const uint32_t modes[] = {0, 0x2400, 0x2401, 0x2402, 0x8511, 0x8512};
    for (uint32_t mode = 0; mode < 6; ++mode) {
        for (uint32_t viewer = 0; viewer < 2; ++viewer) {
            KelvinState s = random_fixed_state(random);
            // The same mode in all four components, even where the chip has no answer; a matrix in every second stage.
            for (uint32_t stage = 0; stage < 4; ++stage) {
                for (uint32_t n = 0; n < 4; ++n) set(s, gfx::kTexGen + 0x10 * stage + 4 * n, modes[stage < 2 ? mode : random.below(6)]);
                set(s, gfx::kTextureMatrixEnable + 4 * stage, stage & 1);
            }
            set(s, gfx::kTexGenView, viewer);
            set(s, gfx::kNormalize, 1);
            const bool same = agrees(random, s, numbered("vertex_texgen_", 2 * mode + viewer).c_str());
            CHECK(same);
            if (!same) std::printf("  mode %x\n", modes[mode]);
        }
    }
}

TEST_CASE(fog_distances) {
    Random random(300);
    for (const uint32_t source : {0u, 1u, 2u, 3u, 6u}) {
        for (const uint32_t mode : {0x2601u, 0x800u, 0x801u, 0x802u, 0x803u, 0x804u}) {
            KelvinState s = random_fixed_state(random);
            set(s, gfx::kFogEnable, 1);
            set(s, gfx::kFogSource, source);
            set(s, gfx::kFogMode, mode);
            set(s, gfx::kSkinMode, random.below(7));
            const bool same = agrees(random, s, ("vertex_fog_source_" + std::to_string(source) + "_" + std::to_string(mode)).c_str());
            CHECK(same);
            if (!same) std::printf("  source %u, mode %x\n", source, mode);
        }
    }
}

TEST_CASE(point_sizes) {
    Random random(400);
    for (unsigned n = 0; n < 10; ++n) {
        KelvinState s = random_fixed_state(random);
        CHECK(agrees(random, s, nullptr));
        set(s, gfx::kPointParametersEnable, 1);
        CHECK(agrees(random, s, "vertex_point_parameters"));
    }
    // What Direct3D gives the chip for a size of 8, a scale of (0, 0, 1) with a viewport 480 high, and sizes from 2 to 32: 8 * 480 / distance pixels.
    KelvinState s;
    s.constants[8] = {1, 0, 0, 0};
    s.constants[9] = {0, 1, 0, 0};
    s.constants[10] = {0, 0, 1, 0};
    s.constants[11] = {0, 0, 0, 1};
    set(s, gfx::kPointParametersEnable, 1);
    const float whole = 1 / (8.0f * 480), range = 30;
    setf(s, gfx::kPointParameters, {0, 0, whole * range * whole * range, range, 0, 0, 0, 2});
    setf(s, gfx::kPointParameters + 24, {-2 / range, 2});           // the bias takes the least size away again
    Shader shader(s);
    const auto size = [&](float distance) { std::array<Vec4, 16> a{}; a[0] = {0, 0, distance, 1}; return shader.run(a).point_size; };
    CHECK_NEAR(size(384), 10, 1e-3);
    CHECK_NEAR(size(192), 20, 1e-3);
    CHECK_NEAR(size(10), 32, 1e-3);
    CHECK_NEAR(size(38400), 2, 1e-3);
    CHECK_NEAR(size(0), 32, 1e-3);
}

// Without light the vertex's colours are the result. Two sides without light have no back colours.
TEST_CASE(colors_without_light) {
    Random random(500);
    for (uint32_t n = 0; n < 16; ++n) {
        KelvinState s = random_fixed_state(random);
        set(s, gfx::kTwoSidedLighting, n & 1);
        set(s, gfx::kSpecularEnable, n >> 1 & 1);
        set(s, gfx::kLightControl, (n >> 2 & 1) | (n >> 3 & 1) << 17);
        CHECK(agrees(random, s, numbered("vertex_unlit_", n).c_str(), 2));
    }
}

// ---- what a shader depends on

static bool equal(const vtx::Materials& a, const vtx::Materials& b) { return a.emission == b.emission && a.ambient == b.ambient && a.diffuse == b.diffuse && a.specular == b.specular; }
static bool equal(const vtx::Flags& a, const vtx::Flags& b) {
    return a.program == b.program && a.attributes == b.attributes && a.specular == b.specular && a.specular_alpha == b.specular_alpha && a.point_parameters == b.point_parameters && a.fog == b.fog
        && a.fog_from == b.fog_from && a.skin == b.skin && a.normalize == b.normalize && a.infinite_viewer == b.infinite_viewer && a.lighting == b.lighting && a.two_sided == b.two_sided
        && a.separate_specular == b.separate_specular && a.local_eye == b.local_eye && a.lights == b.lights && equal(a.front, b.front) && equal(a.back, b.back) && a.texgen == b.texgen
        && a.texture_matrix == b.texture_matrix;
}

TEST_CASE(flags_through_a_key) {
    Random random(600);
    for (unsigned round = 0; round < 500; ++round) {
        vtx::Flags f;
        const auto coin = [&] { return round == 0 || random.coin(); };          // the first has the greatest value in every field
        const auto to = [&](uint32_t greatest) { return round == 0 ? greatest : random.below(greatest + 1); };
        const auto source = [&] { return vtx::Source(to(2)); };
        f.program = coin();
        f.attributes = to(0xFFFF);
        f.specular = coin(); f.specular_alpha = coin(); f.point_parameters = coin();
        f.fog = vtx::Fog(to(6));
        f.fog_from = vtx::FogFrom(to(4));
        f.skin = uint8_t(to(6));
        f.normalize = coin(); f.infinite_viewer = coin(); f.lighting = coin(); f.two_sided = coin(); f.separate_specular = coin(); f.local_eye = coin();
        for (vtx::Light& light : f.lights) light = vtx::Light(to(3));
        f.front = {source(), source(), source(), source()};
        f.back = {source(), source(), source(), source()};
        for (auto& stage : f.texgen) for (vtx::TexGen& mode : stage) mode = vtx::TexGen(to(5));
        for (bool& on : f.texture_matrix) on = coin();
        gfx::Key key;
        vtx::append(f, key);
        CHECK_EQ(key.size(), vtx::kWordsOfFlags);
        CHECK(equal(vtx::read_flags(key), f));
    }
}

TEST_CASE(keys_of_the_fixed_function) {
    Random random(700);
    KelvinState s = random_fixed_state(random), t = random_fixed_state(random);
    CHECK(gfx::vertex_key(s, 0xFFFF) == gfx::vertex_key(t, 0xFFFF));                                 // only numbers differ
    const gfx::Key plain = gfx::vertex_key(s, 0xFFFF);
    const auto with = [&](std::initializer_list<std::pair<uint32_t, uint32_t>> values) { KelvinState u = s; for (const auto& [method, value] : values) set(u, method, value); return gfx::vertex_key(u, 0xFFFF); };
    // What another setting makes meaningless does not make a second shader.
    CHECK(with({{gfx::kLightMask, 0xFFFF}, {gfx::kColorMaterial, 0x1111}}) == plain);
    CHECK(with({{gfx::kFogMode, 0x800}, {gfx::kFogSource, 2}}) == plain);
    CHECK(with({{gfx::kLightControl, 0x20001}}) == plain);
    CHECK(with({{gfx::kTexGenView, 1}}) == plain);
    // What changes the code does.
    const std::vector<gfx::Key> different = {plain, with({{gfx::kLightingEnable, 1}}), with({{gfx::kLightingEnable, 1}, {gfx::kLightMask, 1}}), with({{gfx::kLightingEnable, 1}, {gfx::kLightMask, 2}}),
        with({{gfx::kLightingEnable, 1}, {gfx::kLightMask, 3}}), with({{gfx::kLightingEnable, 1}, {gfx::kLightMask, 4}}), with({{gfx::kLightingEnable, 1}, {gfx::kColorMaterial, 0x10}}),
        with({{gfx::kSkinMode, 1}}), with({{gfx::kSkinMode, 2}}), with({{gfx::kSpecularEnable, 1}}), with({{gfx::kSpecularEnable, 1}, {gfx::kLightControl, 1}}), with({{gfx::kTwoSidedLighting, 1}}),
        with({{gfx::kFogEnable, 1}, {gfx::kFogMode, 0x800}}), with({{gfx::kFogEnable, 1}, {gfx::kFogMode, 0x801}}), with({{gfx::kFogEnable, 1}, {gfx::kFogMode, 0x801}, {gfx::kFogSource, 1}}),
        with({{gfx::kTexGen, 0x2400}}), with({{gfx::kTexGen + 0x10, 0x2400}}), with({{gfx::kTextureMatrixEnable, 1}}), with({{gfx::kPointParametersEnable, 1}}),
        with({{gfx::kTexGen, 0x8512}}), with({{gfx::kTexGen, 0x8512}, {gfx::kTexGenView, 1}})};
    for (size_t a = 0; a < different.size(); ++a) for (size_t b = 0; b < a; ++b) CHECK(different[a] != different[b]);
    // An attribute that no part of the shader reads is not part of it.
    CHECK(gfx::vertex_key(s, 1 | 1 << 1 | 1 << 2 | 1 << 5 | 1 << 13) == gfx::vertex_key(s, 1));
    CHECK(gfx::vertex_key(s, 1 | 1 << 3) != gfx::vertex_key(s, 1));
}

// An attribute without an array has its present value, from the constants.
TEST_CASE(attributes_from_the_constants) {
    Random random(800);
    KelvinState s = random_fixed_state(random);
    set(s, gfx::kNormalize, 1);
    for (uint32_t n = 0; n < 3; ++n) set(s, gfx::kTexGen + 4 * n, 0x8511);
    std::array<Vec4, 16> a = random_fixed_vertex(random);
    for (uint32_t n = 1; n < 16; ++n) { s.attribute[n] = a[n]; }
    Shader shader(s, "vertex_constant_attributes", 1);
    CHECK_EQ(shader.made.inputs.size(), size_t(1));
    std::array<Vec4, 16> given{};
    given[0] = a[0];
    CHECK(same_vertex(shader.run(given), Formulas(s, a).compute()));
}

TEST_MAIN_BEGIN
    RUN(rows_and_methods);
    RUN(skinning);
    RUN(plane_of_the_eye);
    RUN(texture_coordinates);
    RUN(fog_distances);
    RUN(point_sizes);
    RUN(colors_without_light);
    RUN(flags_through_a_key);
    RUN(keys_of_the_fixed_function);
    RUN(attributes_from_the_constants);
TEST_MAIN_END
