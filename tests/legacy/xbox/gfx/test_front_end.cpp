// The 3D class's methods one by one: every one that methods.hpp names reaches the state, the ones with an effect have it, the unknown ones are counted and named once.
#include "chip_guest.hpp"
#include "kelvin/front_end.hpp"
#include "nue_test.h"

using namespace nue::legacy::xbox;
using namespace nue::legacy::xbox::gfx;
using namespace xbox_test;

static std::vector<uint32_t> words;
static void say(uint32_t method, std::initializer_list<uint32_t> values) { words.push_back(methods(0, method, uint32_t(values.size()))); words.insert(words.end(), values); }
static void run(ChipGuest& g) { g.chip.run(words); words.clear(); }
// The state as the renderer sees it now.
static KelvinState state(ChipGuest& g) {
    say(kClear, {0});
    run(g);
    return *g.renderer.last(Asked::Clear)->state;
}

struct Named { const char* name; uint32_t method, words, repeats, stride; };
#define ONE(m) {#m, m, 1, 1, 0}
#define RUN_OF(m, n) {#m, m, n, 1, 0}
#define EACH(m, n, r, s) {#m, m, n, r, s}
static const Named kNamed[] = {
    ONE(kNop), ONE(kWaitIdle), ONE(kFlipRead), ONE(kFlipWrite), ONE(kFlipModulo), ONE(kFlipIncrement), ONE(kFlipStall), ONE(kDmaNotify), ONE(kDmaTextureA), ONE(kDmaTextureB), ONE(kDmaState),
    ONE(kDmaColor), ONE(kDmaZeta), ONE(kDmaVertexA), ONE(kDmaVertexB), ONE(kDmaSemaphore), ONE(kDmaReport), ONE(kClipX), ONE(kClipY), ONE(kSurfaceFormat), ONE(kSurfacePitch), ONE(kColorOffset),
    ONE(kZetaOffset), RUN_OF(kCombinerAlphaIn, 8), ONE(kFinalCombiner0), ONE(kFinalCombiner1), ONE(kControl0), ONE(kLightControl), ONE(kColorMaterial), ONE(kFogMode), ONE(kFogSource),
    ONE(kFogEnable), ONE(kFogColor), ONE(kWindowClipType), RUN_OF(kWindowClipX, 8), RUN_OF(kWindowClipY, 8), ONE(kAlphaTestEnable), ONE(kBlendEnable), ONE(kCullEnable), ONE(kDepthTestEnable),
    ONE(kDitherEnable), ONE(kLightingEnable), ONE(kPointParametersEnable), ONE(kPointSmooth), ONE(kLineSmooth), ONE(kPolygonSmooth), ONE(kSkinMode), ONE(kStencilTestEnable),
    ONE(kOffsetPointEnable), ONE(kOffsetLineEnable), ONE(kOffsetFillEnable), ONE(kAlphaFunction), ONE(kAlphaReference), ONE(kBlendSource), ONE(kBlendDestination), ONE(kBlendColor),
    ONE(kBlendEquation), ONE(kDepthFunction), ONE(kColorMask), ONE(kDepthWrite), ONE(kStencilWriteMask), ONE(kStencilFunction), ONE(kStencilReference), ONE(kStencilReadMask), ONE(kStencilFail),
    ONE(kStencilDepthFail), ONE(kStencilPass), ONE(kShadeMode), ONE(kLineWidth), ONE(kOffsetFactor), ONE(kOffsetUnits), ONE(kPolygonModeFront), ONE(kPolygonModeBack), ONE(kDepthMinimum),
    ONE(kDepthMaximum), ONE(kCullFace), ONE(kFrontFace), ONE(kNormalize), RUN_OF(kMaterialEmission, 3), ONE(kMaterialAlpha), ONE(kSpecularEnable), ONE(kLightMask), EACH(kTexGen, 4, 4, 0x10),
    RUN_OF(kTextureMatrixEnable, 4), ONE(kPointSize), RUN_OF(kProjection, 16), EACH(kModelView, 16, 4, 0x40), EACH(kInverseModelView, 16, 4, 0x40), RUN_OF(kComposite, 16),
    EACH(kTextureMatrix, 16, 4, 0x40), EACH(kTexGenPlane, 16, 4, 0x40), RUN_OF(kFogParameters, 3), ONE(kTexGenView), RUN_OF(kFogPlane, 4), RUN_OF(kSpecularParameters, 6), ONE(kSwathWidth),
    ONE(kProvokingVertex), RUN_OF(kSceneAmbient, 3), RUN_OF(kViewportOffset, 4), RUN_OF(kPointParameters, 8), RUN_OF(kEyePosition, 4), RUN_OF(kCombinerConstant0, 8),
    RUN_OF(kCombinerConstant1, 8), RUN_OF(kCombinerAlphaOut, 8), RUN_OF(kCombinerColorIn, 8), RUN_OF(kColorKey, 4), RUN_OF(kViewportScale, 4), RUN_OF(kProgramData, 32), RUN_OF(kConstantData, 32),
    EACH(kBackLight, 9, 8, 0x40), EACH(kLightAmbient, 3, 8, 0x80), EACH(kLightDiffuse, 3, 8, 0x80), EACH(kLightSpecular, 3, 8, 0x80), EACH(kLightRange, 1, 8, 0x80),
    EACH(kLightHalfVector, 3, 8, 0x80), EACH(kLightDirection, 3, 8, 0x80), EACH(kLightSpotFalloff, 3, 8, 0x80), EACH(kLightSpotDirection, 4, 8, 0x80), EACH(kLightPosition, 3, 8, 0x80),
    EACH(kLightAttenuation, 3, 8, 0x80), ONE(kPolygonStippleEnable), RUN_OF(kPolygonStipple, 32), RUN_OF(kVertex3f, 3), RUN_OF(kVertex4f, 4), RUN_OF(kNormal3f, 3), RUN_OF(kNormal3s, 2),
    RUN_OF(kDiffuse4f, 4), RUN_OF(kDiffuse3f, 3), ONE(kDiffuse4ub), RUN_OF(kSpecular4f, 4), RUN_OF(kSpecular3f, 3), ONE(kSpecular4ub), RUN_OF(kTexCoord0_2f, 2), ONE(kTexCoord0_2s),
    RUN_OF(kTexCoord0_4f, 4), RUN_OF(kTexCoord0_4s, 2), RUN_OF(kTexCoord1_2f, 2), ONE(kTexCoord1_2s), RUN_OF(kTexCoord1_4f, 4), RUN_OF(kTexCoord1_4s, 2), RUN_OF(kTexCoord2_2f, 2),
    ONE(kTexCoord2_2s), RUN_OF(kTexCoord2_4f, 4), RUN_OF(kTexCoord2_4s, 2), RUN_OF(kTexCoord3_2f, 2), ONE(kTexCoord3_2s), RUN_OF(kTexCoord3_4f, 4), RUN_OF(kTexCoord3_4s, 2), ONE(kFogCoord),
    ONE(kWeight1f), RUN_OF(kWeight2f, 2), RUN_OF(kWeight3f, 3), RUN_OF(kWeight4f, 4), ONE(kEdgeFlag), ONE(kVertexCacheInvalidate), RUN_OF(kVertexArrayOffset, 16), RUN_OF(kVertexArrayFormat, 16),
    RUN_OF(kBackSceneAmbient, 3), ONE(kBackMaterialAlpha), RUN_OF(kBackMaterialEmission, 3), ONE(kLogicOpEnable), ONE(kLogicOp), ONE(kTwoSidedLighting), ONE(kReportClear), ONE(kPixelCountEnable),
    ONE(kReportGet), RUN_OF(kEyeDirection, 3), ONE(kClipPlaneMode), ONE(kBeginEnd), ONE(kElements16), ONE(kElement32), ONE(kDrawArrays), ONE(kInlineArray), RUN_OF(kEyeVector, 3),
    RUN_OF(kAttribute2f, 32), RUN_OF(kAttribute2s, 16), RUN_OF(kAttribute4ub, 16), RUN_OF(kAttribute4s, 32), RUN_OF(kAttribute4f, 64), EACH(kTextureOffset, 1, 4, 0x40),
    EACH(kTextureFormat, 1, 4, 0x40), EACH(kTextureAddress, 1, 4, 0x40), EACH(kTextureControl0, 1, 4, 0x40), EACH(kTextureControl1, 1, 4, 0x40), EACH(kTextureFilter, 1, 4, 0x40),
    EACH(kTextureImageRect, 1, 4, 0x40), EACH(kTexturePalette, 1, 4, 0x40), EACH(kTextureBorderColor, 1, 4, 0x40), EACH(kTextureBumpMatrix, 4, 4, 0x40), EACH(kTextureBumpScale, 1, 4, 0x40),
    EACH(kTextureBumpOffset, 1, 4, 0x40), ONE(kSemaphoreOffset), ONE(kSemaphoreRelease), ONE(kDepthClampControl), ONE(kMultisampleControl), ONE(kZetaCompressEnable), ONE(kOccludeCullEnable),
    ONE(kZetaClearValue), ONE(kColorClearValue), ONE(kClear), ONE(kClearRectX), ONE(kClearRectY), ONE(kFinalConstant0), ONE(kFinalConstant1), RUN_OF(kBackSpecularParameters, 6),
    RUN_OF(kCombinerColorOut, 8), ONE(kCombinerControl), ONE(kShadowSlope), ONE(kShadowFunction), ONE(kStagePrograms), ONE(kDotMapping), ONE(kStageInputs), RUN_OF(kProgramRunData, 4),
    ONE(kProgramRun), ONE(kVertexMode), ONE(kProgramWritesConstants), ONE(kProgramLoad), ONE(kProgramStart), ONE(kConstantLoad),
};

TEST_CASE(every_named_method) {
    // Those that only change the state: each with a value of its own, then all of them looked at once.
    ChipGuest g(false);
    std::vector<uint32_t> expected(kMethodEnd / 4, 0);
    for (const Named& n : kNamed)
        for (uint32_t r = 0; r < n.repeats; ++r)
            for (uint32_t w = 0; w < n.words; ++w) {
                const uint32_t method = n.method + r * n.stride + 4 * w;
                const MethodKind kind = method_kind(method);
                if (kind == MethodKind::Unknown) std::printf("  %s at %04X is not in the table\n", n.name, unsigned(method));
                CHECK(kind != MethodKind::Unknown);
                if (kind != MethodKind::State && kind != MethodKind::Mirrored && kind != MethodKind::VertexData && kind != MethodKind::ClearValue) continue;
                expected[method / 4] = 0x3F000000 + method;
                say(method, {expected[method / 4]});
            }
    const KelvinState s = state(g);
    unsigned wrong = 0;
    for (uint32_t m = 0; m < kMethodEnd / 4; ++m)
        if (expected[m] && s.registers[m] != expected[m] && ++wrong < 5) std::printf("  method %04X has %08X\n", unsigned(4 * m), unsigned(s.registers[m]));
    CHECK_EQ(wrong, 0u);
    // the matrices lie in the constants as well
    float f;
    const uint32_t bits_of = 0x3F000000 + kComposite + 4 * 6;
    std::memcpy(&f, &bits_of, 4);
    CHECK_EQ(s.constants[1][2], f);
    CHECK(g.machine.logged.empty());
}

TEST_CASE(unknown_methods) {
    ChipGuest g(false);
    say(0xA04, {1}); say(0xA04, {2}); say(0x18C, {1}); say(0x1B18, {1});
    const KelvinState s = state(g);
    CHECK_EQ(g.machine.logged.size(), size_t(3));
    CHECK(!g.machine.logged.empty() && g.machine.logged[0].find("class 97 method 0A04 is not known") != std::string::npos);
    CHECK_EQ(s.registers[0xA04 / 4], 2u);
}

TEST_CASE(uploads) {
    ChipGuest g(false);
    say(kProgramLoad, {134});
    say(kProgramData, {1, 2, 3, 4, 5, 6, 7, 8});                    // two slots, the load address moves on
    say(kConstantLoad, {190});
    say(kConstantData, {bits(1), bits(2), bits(3), bits(4)});
    say(kConstantData, {bits(5), bits(6), bits(7), bits(8)});       // from the first of the 32 methods again
    KelvinState s = state(g);
    for (uint32_t n = 0; n < 8; ++n) CHECK_EQ(s.program[134 + n / 4][n % 4], n + 1);
    for (uint32_t n = 0; n < 8; ++n) CHECK_EQ(s.constants[190 + n / 4][n % 4], float(n + 1));
    // beyond the end: said once, nothing else is written
    say(kConstantData, {bits(9), bits(9), bits(9), bits(9)});
    say(kProgramData, {9, 9, 9, 9});
    const uint32_t program = s.program_version, constants = s.constants_version;
    s = state(g);
    CHECK_EQ(g.machine.logged.size(), size_t(2));
    CHECK(s.program_version == program && s.constants_version == constants && s.constants[0][0] == 0 && s.program[0][0] == 0);
    // the versions grow with a change, so that nobody uses an old translation
    say(kProgramLoad, {0});
    say(kProgramData, {0, 1, 2, 3});
    s = state(g);
    CHECK(s.program_version != program && s.constants_version == constants);
}

// The fixed function's matrices and vectors are rows of the constants: written there, seen here, and the other way round.
TEST_CASE(shared_rows) {
    ChipGuest g(false);
    say(kViewportOffset, {bits(320.5f), bits(240.5f), bits(0), bits(0)});
    say(kViewportScale, {bits(320), bits(-240), bits(16777215), bits(0)});
    say(kTextureMatrix + 0x40 * 2 + 0x10, {bits(1), bits(2), bits(3), bits(4)});
    say(kConstantLoad, {0x00});
    say(kConstantData, {bits(10), bits(11), bits(12), bits(13)});
    say(kConstantLoad, {0x38});
    say(kConstantData, {bits(20), bits(21), bits(22), bits(23)});
    const KelvinState s = state(g);
    CHECK(s.constants[0x3B][0] == 320.5f && s.constants[0x3B][1] == 240.5f);        // the two rows that the SDK's vertex programs end with
    CHECK(s.constants[0x3A][1] == -240.0f && s.constants[0x3A][2] == 16777215.0f);
    CHECK(s.constants[0x55][0] == 1.0f && s.constants[0x55][3] == 4.0f);
    CHECK(s.getf(kComposite) == 10.0f && s.getf(kComposite + 12) == 13.0f && s.getf(kComposite + 16) == 0.0f);
    CHECK(s.getf(kEyePosition + 4) == 21.0f);
}

TEST_CASE(run_a_program) {
    ChipGuest g(false);
    // MOV c[5], v0 and then MOV c[6], -c[5] with the end: only constants come out of it. Fields as in the vertex programs' own encoding.
    say(kProgramLoad, {10});
    say(kProgramData, {0x00000000, 0x0020001B, 0x0836106C, 0x2070F028});
    say(kProgramData, {0x00000000, 0x0020A11B, 0x0C36106C, 0x2070F031});
    say(kProgramRunData, {bits(1), bits(-2), bits(3), bits(4)});
    say(kProgramRun, {10});
    KelvinState s = state(g);
    CHECK(s.constants[5][0] == 1.0f && s.constants[5][1] == -2.0f && s.constants[5][2] == 3.0f && s.constants[5][3] == 4.0f);
    CHECK(s.constants[6][0] == -1.0f && s.constants[6][1] == 2.0f && s.constants[6][2] == -3.0f && s.constants[6][3] == -4.0f);
    CHECK(s.constants[4][0] == 0.0f && s.constants[7][0] == 0.0f);
    CHECK(s.getf(kProjection + 0x10) == 1.0f);                      // row 5 is the projection's second
    // ARL A0.x, v0.x and MOV c[20], c[A0.x + 8]: a constant by a computed number
    say(kConstantLoad, {8 + 3});
    say(kConstantData, {bits(7), bits(8), bits(9), bits(10)});
    say(kProgramLoad, {20});
    say(kProgramData, {0x00000000, 0x01A00000, 0x0836106C, 0x20700000, 0x00000000, 0x0021001B, 0x0C36106C, 0x2070F0A3});
    say(kProgramRunData, {bits(3.5f)});
    say(kProgramRun, {20});
    s = state(g);
    CHECK(s.constants[20][0] == 7.0f && s.constants[20][3] == 10.0f);
    CHECK(g.machine.logged.empty());
    // the same, far outside the constants: said, and nothing is written
    say(kProgramRunData, {bits(1000)});
    say(kProgramRun, {20});
    CHECK(state(g).constants[20][0] == 7.0f);
    CHECK_EQ(g.machine.logged.size(), size_t(1));
    // one without an end stops at the last slot
    say(kProgramRun, {135});
    s = state(g);
    CHECK_EQ(g.machine.logged.size(), size_t(2));
}

TEST_CASE(fences_and_queries) {
    ChipGuest g(false);
    g.start();
    g.memory(0x103, 0x30000, 0x1F);                                 // semaphores and reports
    // The value reaches memory when everything before it has: the renderer is asked first.
    uint32_t at_finish = 1;
    g.renderer.hook = [&](const Call& c) { if (c.what == Asked::Finish) at_finish = g.ram32(0x30010); };
    g.push({methods(0, 0, 1), kHandle3d, methods(0, kDmaSemaphore, 2), 0x103, 0x103, methods(0, kSemaphoreOffset, 2), 0x10, 0xBEEF});
    CHECK_EQ(g.ram32(0x30010), 0xBEEFu);
    CHECK_EQ(at_finish, 0u);
    CHECK_EQ(g.renderer.count(Asked::Finish), 1u);
    g.push({methods(0, kSemaphoreOffset, 2), 0xFF000000, 1});       // outside its object: nowhere
    CHECK_EQ(g.renderer.count(Asked::Finish), 1u);
    CHECK_EQ(g.machine.logged.size(), size_t(1));
    // passing pixels
    g.push({methods(0, kReportClear, 1), 1, methods(0, kReportGet, 1), 0x01000010});
    CHECK_EQ(g.renderer.count(Asked::ResetCount), 1u);
    CHECK_EQ(g.renderer.count(Asked::Report), 1u);
    CHECK_EQ(g.renderer.last(Asked::Report)->value, 0x30010u);
    // the game's fence: the pattern's colour on subchannel 5, read back from PGRAPH
    g.object(kHandle2d + 0x44, 1, {0x44});
    g.push({methods(5, 0, 1), kHandle2d + 0x44, methods(5, 0x310, 1), 0x0001C0DE});
    CHECK_EQ(g.reg(0x400B10), 0x0001C0DEu);
    CHECK_EQ(g.renderer.count(Asked::Finish), 2u);
}

TEST_MAIN_BEGIN
    RUN(every_named_method);
    RUN(unknown_methods);
    RUN(uploads);
    RUN(shared_rows);
    RUN(run_a_program);
    RUN(fences_and_queries);
TEST_MAIN_END
