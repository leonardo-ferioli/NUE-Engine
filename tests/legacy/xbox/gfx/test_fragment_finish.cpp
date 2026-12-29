// The rest of a fragment: vertex colours, fog, the alpha test, the depth; what a key depends on; what the renderer is told about the shader.
#include "fragment/layout.hpp"
#include "fragment_eval.hpp"

using namespace xbox_test;

namespace {

float exp2_of(float v) { return std::exp2(v); }

// The words of a shader that decorate the input at a location as flat.
bool is_flat(const std::vector<uint32_t>& spirv, uint32_t location) {
    using namespace nue::legacy::xbox::gfx;
    uint32_t variable = 0;
    for (const bool find : {true, false}) {
        for (size_t at = 5; at < spirv.size(); at += std::max(spirv[at] >> 16, 1u)) {
            if ((spirv[at] & 0xFFFF) != spv::OpDecorate) continue;
            if (find && spirv[at + 2] == spv::DecLocation && spirv[at + 3] == location && !variable) variable = spirv[at + 1];
            if (!find && spirv[at + 1] == variable && spirv[at + 2] == spv::DecFlat) return true;
        }
    }
    return false;
}

}  // namespace

TEST_CASE(alpha_test) {
    static constexpr bool kPasses[8][3] = {                         // alpha less than, equal to, greater than the reference
        {false, false, false}, {true, false, false}, {false, true, false}, {true, true, false}, {false, false, true}, {true, false, true}, {false, true, true}, {true, true, true},
    };
    Scene scene;
    scene.show(Diffuse);
    set(scene.s, gfx::kAlphaTestEnable, 1);
    set(scene.s, gfx::kAlphaReference, 128);
    for (uint32_t function = 0; function < 8; ++function) {
        set(scene.s, gfx::kAlphaFunction, 0x200 + function);
        scene.name = "alpha_test_" + std::to_string(function);
        for (int side = -1; side <= 1; ++side) {
            for (const float rest : {-0.4f, 0.0f, 0.4f}) {          // it is the byte that is compared
                scene.inputs[0] = {1, 1, 1, (128 + float(side) + rest) / 255};
                CHECK_EQ(scene.run().drawn, kPasses[function][side + 1]);
            }
        }
    }
    set(scene.s, gfx::kAlphaTestEnable, 0);
    set(scene.s, gfx::kAlphaFunction, 0x200);
    CHECK(scene.run().drawn);
}

TEST_CASE(two_sides) {
    Scene scene;
    scene.name = "two_sides";
    scene.inputs[0] = {1, 0, 0, 0.25f};
    scene.inputs[1] = {0, 1, 0, 0.5f};
    scene.inputs[2] = {0, 0, 1, 0.75f};
    scene.inputs[3] = {0, 1, 1, 1};
    set(scene.s, gfx::kTwoSidedLighting, 1);
    for (const bool front : {true, false}) {
        scene.front = front;
        scene.show(Diffuse);
        check_color(scene.run(), scene.inputs[front ? 0 : 2]);
        scene.show(Specular);
        check_color(scene.run(), scene.inputs[front ? 1 : 3]);
    }
    set(scene.s, gfx::kTwoSidedLighting, 0);
    check_color(scene.run(), scene.inputs[1]);
}
TEST_CASE(flat_shading) {
    Scene scene;
    scene.name = "flat";
    set(scene.s, gfx::kTwoSidedLighting, 1);
    scene.stage(0, 1);
    scene.combiner(0, words(Diffuse, T0, Specular, One), to(0, 0, R0), 0, 0);
    set(scene.s, gfx::kShadeMode, 0x1D01);
    for (uint32_t location = 0; location < 4; ++location) CHECK(!is_flat(scene.shader().spirv, location));
    set(scene.s, gfx::kShadeMode, 0x1D00);
    for (uint32_t location = 0; location < 4; ++location) CHECK(is_flat(scene.shader().spirv, location));
    CHECK(!is_flat(scene.shader().spirv, 5));                       // coordinates are never flat
    scene.run();
}

// Direct3D's end of a pixel: fog's alpha blends the colour with the fog's.
TEST_CASE(fog) {
    Scene scene;
    scene.name = "fog";
    set(scene.s, gfx::kFogColor, 0xFF204080);                       // blue 20, green 40, red 80
    scene.inputs[0] = {1, 0.5f, 0, 0.5f};
    set(scene.s, gfx::kFinalCombiner0, words(Fog | Alpha, Diffuse, Fog, Zero));
    set(scene.s, gfx::kFinalCombiner1, (Diffuse | Alpha) << 8 | 0x80);
    set(scene.s, gfx::kFogEnable, 1);
    const auto mixed = [&](float factor) { return Vec4{factor + (1 - factor) * 128 / 255, factor * 0.5f + (1 - factor) * 64 / 255, (1 - factor) * 32 / 255, 0.5f}; };
    set(scene.s, gfx::kFogMode, 0x2601);                            // linear: the factor of the vertices, between 0 and 1
    for (const float factor : {-1.0f, 0.0f, 0.25f, 1.0f, 7.0f}) {
        scene.inputs[4] = {factor, 100, 0, 1};
        check_color(scene.run(), mixed(std::clamp(factor, 0.0f, 1.0f)));
    }
    // The curves are computed here from the distance, with a bias of 1.5 as Direct3D has it
    setf(scene.s, gfx::kFogParameters, 1.5f);
    setf(scene.s, gfx::kFogParameters + 4, -0.01f);
    const struct { uint32_t mode; float factor; } curves[] = {
        {0x800, exp2_of(16 * -0.05f)}, {0x802, exp2_of(-16 * 0.05f)}, {0x801, exp2_of(-32 * 0.05f * 0.05f)}, {0x803, exp2_of(-32 * 0.05f * 0.05f)},
    };
    scene.inputs[4] = {0.125f, 5, 0, 1};
    for (const auto& curve : curves) {
        set(scene.s, gfx::kFogMode, curve.mode);
        scene.name = "fog_" + std::to_string(curve.mode);
        check_color(scene.run(), mixed(curve.factor));
    }
    scene.inputs[4] = {0.125f, std::numeric_limits<float>::infinity(), 0, 1};                   // no distance: what the vertices say
    check_color(scene.run(), mixed(0.125f));
    set(scene.s, gfx::kFogEnable, 0);
    scene.inputs[4] = {1, 5, 0, 1};
    check_color(scene.run(), mixed(1));
}

// The w-buffer: depth is the fragment's w.
TEST_CASE(depth_is_w) {
    Scene scene;
    scene.name = "w_buffer";
    CHECK(!scene.shader().writes_depth);
    set(scene.s, gfx::kControl0, 1u << 16);
    CHECK(scene.shader().writes_depth);
    scene.target.depth_maximum = 65535;
    scene.w = 256.5f;
    CHECK_NEAR(scene.run().depth * 65535, 256, 1e-2);
    set(scene.s, gfx::kControl0, 1u << 16 | 1u << 12);
    CHECK_NEAR(scene.run().depth * 65535, 256.5f, 1e-2);
    scene.w = 1e6f;
    CHECK_NEAR(scene.run().depth, 1, 1e-6);
}

TEST_CASE(what_a_key_depends_on) {
    Scene scene;
    for (uint32_t n = 0; n < 4; ++n) scene.stage(n, 1);
    scene.combiner(0, words(T0, Diffuse, T1, C0), to(0, 0, R0), words(T0 | Alpha, One, 0, 0), to(R0, 0, 0));
    scene.show(R0);
    set(scene.s, gfx::kAlphaTestEnable, 1);
    set(scene.s, gfx::kAlphaFunction, 0x204);
    const gfx::Key key = gfx::fragment_key(scene.s);
    const auto same = [&](uint32_t method, uint32_t value) { gfx::KelvinState s = scene.s; set(s, method, value); return gfx::fragment_key(s) == key; };

    // Numbers are constants
    for (const uint32_t method : {gfx::kCombinerConstant0, gfx::kCombinerConstant1, gfx::kFinalConstant0, gfx::kFogColor, gfx::kAlphaReference, gfx::kColorKey, gfx::kTextureBumpMatrix,
                                  gfx::kTextureBumpScale, gfx::kEyeVector, gfx::kClipPlaneMode, gfx::kTextureOffset, gfx::kTextureAddress, gfx::kTextureImageRect, gfx::kFogParameters}) CHECK(same(method, 0x3F800000));
    CHECK(same(gfx::kCombinerControl, 1u << 12 | 1));               // a constant for each stage
    CHECK(same(gfx::kTextureFormat, 0x12u << 8 | 2u << 4 | 8u | 1u << 16));                     // rows instead of the swizzled order
    // What nothing reads
    CHECK(same(gfx::kCombinerColorIn + 4, 0x12345678) && same(gfx::kCombinerColorOut + 4, 0xC00));                              // a stage that is not counted
    CHECK(same(gfx::kCombinerControl, 1u << 8 | 1));                // the bit of a selection that nobody makes
    CHECK(same(gfx::kDotMapping, 0x111) && same(gfx::kStageInputs, 1u << 16) && same(gfx::kShadowFunction, 3) && same(gfx::kFogMode, 0x800));
    CHECK(same(gfx::kCombinerAlphaIn, words(T0 | Alpha, One, T2, T3)));                         // C and D, whose product goes nowhere
    // The code
    CHECK(!same(gfx::kCombinerColorIn, words(T0, Diffuse, T1, C1)) && !same(gfx::kCombinerColorOut, to(0, 0, R0, Halved)) && !same(gfx::kStagePrograms, 1));
    CHECK(!same(gfx::kAlphaFunction, 0x203) && !same(gfx::kTwoSidedLighting, 1) && !same(gfx::kShadeMode, 0x1D00) && !same(gfx::kControl0, 1u << 16));
    CHECK(!same(gfx::kTextureControl0, 1u << 30 | 3) && !same(gfx::kTextureControl0, 1u << 30 | 4) && !same(gfx::kTextureFilter, 1u << 16 | 1u << 24 | 1u << 29));
    CHECK(!same(gfx::kFinalCombiner1, 0) && !same(gfx::kTextureControl0 + 0x80, 0));
    // The colours' settings, when no colour is read
    Scene none;
    gfx::KelvinState s = none.s;
    set(s, gfx::kTwoSidedLighting, 1);
    set(s, gfx::kShadeMode, 0x1D00);
    CHECK(gfx::fragment_key(s) == gfx::fragment_key(none.s));
}

TEST_CASE(bindings) {
    using nue::d3d11x::BindingKind;
    using nue::d3d11x::dxbc::ResourceDim;
    Scene scene;
    scene.stage(1, 1);
    scene.stage(3, 3);
    scene.set_stage(3, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 4u | 8u | 1u << 16);
    const nue::d3d11x::TranslatedShader made = scene.shader();
    CHECK(made.kind == nue::d3d11x::dxbc::ShaderKind::Pixel && made.color_outputs == 1 && !made.writes_depth && !made.uses_discard);
    CHECK_EQ(made.bindings.size(), 5u);
    for (uint32_t n = 0; n < made.bindings.size(); ++n) CHECK_EQ(made.bindings[n].binding, n);
    CHECK(made.bindings[0].kind == BindingKind::ConstantBuffer && made.bindings[0].slot == 0 && made.bindings[0].size == gfx::frag::kRows * 16);
    CHECK(made.bindings[1].kind == BindingKind::Texture && made.bindings[1].slot == 1 && made.bindings[1].dim == ResourceDim::Texture2D);
    CHECK(made.bindings[1].type == nue::d3d11x::dxbc::ReturnType::Float);
    CHECK(made.bindings[2].kind == BindingKind::Sampler && made.bindings[2].slot == 1);
    CHECK(made.bindings[3].kind == BindingKind::Texture && made.bindings[3].slot == 3 && made.bindings[3].dim == ResourceDim::TextureCube);
    CHECK(made.bindings[4].kind == BindingKind::Sampler && made.bindings[4].slot == 3);
    gfx::Constants constants;
    gfx::fragment_constants(scene.s, {640, 480}, constants);
    CHECK_EQ(constants.size(), size_t(gfx::frag::kRows));
    set(scene.s, gfx::kTextureControl0 + 0x40, 1u << 30 | 4);
    CHECK(scene.shader().uses_discard);
}
// A key from a trace may be damaged: it gives a shader all the same.
TEST_CASE(short_keys) {
    Scene scene;
    scene.combiner(3, words(T0, Diffuse, T1, C0), to(0, 0, R0), 0, 0);
    gfx::Key key = gfx::fragment_key(scene.s);
    while (!key.empty()) {
        key.pop_back();
        SpirvEval e(gfx::fragment_shader(key).spirv);
        CHECK(e.error.empty());
    }
}

TEST_MAIN_BEGIN
    RUN(alpha_test);
    RUN(two_sides);
    RUN(flat_shading);
    RUN(fog);
    RUN(depth_is_w);
    RUN(what_a_key_depends_on);
    RUN(bindings);
    RUN(short_keys);
TEST_MAIN_END
