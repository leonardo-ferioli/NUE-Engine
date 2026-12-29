// Methods of the 3D class, 0x97, by offset. Numbers: envytools' rnndb (MIT, docs/THIRD_PARTY_XBOX.md) for those that are there; the rest are facts read in emulators and
// in homebrew, under names of this module. `[n]` in a comment: n methods in a row, 4 bytes apart.
#pragma once
#include <cstdint>

namespace nue::legacy::xbox::gfx {

enum Method : uint32_t {
    // control
    kBindObject = 0x000, kNop = 0x100, kWaitIdle = 0x110, kFlipRead = 0x120, kFlipWrite = 0x124, kFlipModulo = 0x128, kFlipIncrement = 0x12C, kFlipStall = 0x130,
    kDmaNotify = 0x180, kDmaTextureA = 0x184, kDmaTextureB = 0x188, kDmaState = 0x190, kDmaColor = 0x194, kDmaZeta = 0x198, kDmaVertexA = 0x19C, kDmaVertexB = 0x1A0, kDmaSemaphore = 0x1A4,
    kDmaReport = 0x1A8,
    // surface
    kClipX = 0x200, kClipY = 0x204, kSurfaceFormat = 0x208, kSurfacePitch = 0x20C, kColorOffset = 0x210, kZetaOffset = 0x214,
    // register combiners: inputs of the alpha part [8], final combiner
    kCombinerAlphaIn = 0x260, kFinalCombiner0 = 0x288, kFinalCombiner1 = 0x28C,
    kControl0 = 0x290, kLightControl = 0x294, kColorMaterial = 0x298, kFogMode = 0x29C, kFogSource = 0x2A0, kFogEnable = 0x2A4, kFogColor = 0x2A8, kWindowClipType = 0x2B4,
    kWindowClipX = 0x2C0 /* [8] */, kWindowClipY = 0x2E0 /* [8] */,
    // raster state
    kAlphaTestEnable = 0x300, kBlendEnable = 0x304, kCullEnable = 0x308, kDepthTestEnable = 0x30C, kDitherEnable = 0x310, kLightingEnable = 0x314, kPointParametersEnable = 0x318,
    kPointSmooth = 0x31C, kLineSmooth = 0x320, kPolygonSmooth = 0x324, kSkinMode = 0x328, kStencilTestEnable = 0x32C, kOffsetPointEnable = 0x330, kOffsetLineEnable = 0x334,
    kOffsetFillEnable = 0x338, kAlphaFunction = 0x33C, kAlphaReference = 0x340, kBlendSource = 0x344, kBlendDestination = 0x348, kBlendColor = 0x34C, kBlendEquation = 0x350,
    kDepthFunction = 0x354, kColorMask = 0x358, kDepthWrite = 0x35C, kStencilWriteMask = 0x360, kStencilFunction = 0x364, kStencilReference = 0x368, kStencilReadMask = 0x36C,
    kStencilFail = 0x370, kStencilDepthFail = 0x374, kStencilPass = 0x378, kShadeMode = 0x37C, kLineWidth = 0x380 /* in 1/8 pixel */, kOffsetFactor = 0x384, kOffsetUnits = 0x388, kPolygonModeFront = 0x38C,
    kPolygonModeBack = 0x390, kDepthMinimum = 0x394, kDepthMaximum = 0x398, kCullFace = 0x39C, kFrontFace = 0x3A0, kNormalize = 0x3A4,
    // fixed function
    kMaterialEmission = 0x3A8 /* [3] */, kMaterialAlpha = 0x3B4, kSpecularEnable = 0x3B8, kLightMask = 0x3BC, kTexGen = 0x3C0 /* s t r q, 0x10 per stage */, kTextureMatrixEnable = 0x420 /* [4] */,
    kPointSize = 0x43C, kProjection = 0x440 /* [16] */, kModelView = 0x480 /* [16], 4 of them */, kInverseModelView = 0x580 /* [16], 4 of them */, kComposite = 0x680 /* [16] */,
    kTextureMatrix = 0x6C0 /* [16], 4 of them */, kTexGenPlane = 0x840 /* [4] for s t r q, 0x40 per stage */, kFogParameters = 0x9C0 /* [3] */, kTexGenView = 0x9CC, kFogPlane = 0x9D0 /* [4] */,
    kSpecularParameters = 0x9E0 /* [6] */, kSwathWidth = 0x9F8, kProvokingVertex = 0x9FC, kSceneAmbient = 0xA10 /* [3] */, kViewportOffset = 0xA20 /* [4] */, kPointParameters = 0xA30 /* [8] */,
    kEyePosition = 0xA50 /* [4] */,
    // register combiners, by stage [8]
    kCombinerConstant0 = 0xA60, kCombinerConstant1 = 0xA80, kCombinerAlphaOut = 0xAA0, kCombinerColorIn = 0xAC0,
    kColorKey = 0xAE0 /* [4] */, kViewportScale = 0xAF0 /* [4] */,
    kProgramData = 0xB00 /* [32] */, kConstantData = 0xB80 /* [32] */,
    kBackLight = 0xC00 /* as kLight, colours only, 0x40 per light */,
    // light n at + 0x80 * n
    kLightAmbient = 0x1000 /* [3] */, kLightDiffuse = 0x100C /* [3] */, kLightSpecular = 0x1018 /* [3] */, kLightRange = 0x1024, kLightHalfVector = 0x1028 /* [3] */,
    kLightDirection = 0x1034 /* [3] */, kLightSpotFalloff = 0x1040 /* [3] */, kLightSpotDirection = 0x104C /* [4] */, kLightPosition = 0x105C /* [3] */, kLightAttenuation = 0x1068 /* [3] */,
    kPolygonStippleEnable = 0x147C, kPolygonStipple = 0x1480 /* [32] */,
    // the vertex that is being given by hand, by meaning; then by attribute number
    kVertex3f = 0x1500, kVertex4f = 0x1518, kNormal3f = 0x1530, kNormal3s = 0x1540, kDiffuse4f = 0x1550, kDiffuse3f = 0x1560, kDiffuse4ub = 0x156C, kSpecular4f = 0x1570, kSpecular3f = 0x1580,
    kSpecular4ub = 0x158C, kTexCoord0_2f = 0x1590, kTexCoord0_2s = 0x1598, kTexCoord0_4f = 0x15A0, kTexCoord0_4s = 0x15B0, kTexCoord1_2f = 0x15B8, kTexCoord1_2s = 0x15C0, kTexCoord1_4f = 0x15C8,
    kTexCoord1_4s = 0x15D8, kTexCoord2_2f = 0x15E0, kTexCoord2_2s = 0x15E8, kTexCoord2_4f = 0x15F0, kTexCoord2_4s = 0x1600, kTexCoord3_2f = 0x1608, kTexCoord3_2s = 0x1610, kTexCoord3_4f = 0x1620,
    kTexCoord3_4s = 0x1630, kFogCoord = 0x1698, kWeight1f = 0x169C, kWeight2f = 0x16A0, kWeight3f = 0x16B0, kWeight4f = 0x16C0,
    kEdgeFlag = 0x16BC, kVertexCacheInvalidate = 0x1710,
    kVertexArrayOffset = 0x1720 /* [16] */, kVertexArrayFormat = 0x1760 /* [16] */,
    kBackSceneAmbient = 0x17A0 /* [3] */, kBackMaterialAlpha = 0x17AC, kBackMaterialEmission = 0x17B0 /* [3] */, kLogicOpEnable = 0x17BC, kLogicOp = 0x17C0, kTwoSidedLighting = 0x17C4,
    kReportClear = 0x17C8, kPixelCountEnable = 0x17CC, kReportGet = 0x17D0, kEyeDirection = 0x17E0 /* [3] */, kClipPlaneMode = 0x17F8,
    // drawing
    kBeginEnd = 0x17FC, kElements16 = 0x1800, kElement32 = 0x1808, kDrawArrays = 0x1810, kInlineArray = 0x1818, kEyeVector = 0x181C /* [3] */,
    kAttribute2f = 0x1880 /* 8 bytes each */, kAttribute2s = 0x1900 /* 4 */, kAttribute4ub = 0x1940 /* 4 */, kAttribute4s = 0x1980 /* 8 */, kAttribute4f = 0x1A00 /* 16 */,
    // texture stage s at + 0x40 * s
    kTextureOffset = 0x1B00, kTextureFormat = 0x1B04, kTextureAddress = 0x1B08, kTextureControl0 = 0x1B0C, kTextureControl1 = 0x1B10, kTextureFilter = 0x1B14, kTextureImageRect = 0x1B1C,
    kTexturePalette = 0x1B20, kTextureBorderColor = 0x1B24, kTextureBumpMatrix = 0x1B28 /* [4] */, kTextureBumpScale = 0x1B38, kTextureBumpOffset = 0x1B3C,
    kSemaphoreOffset = 0x1D6C, kSemaphoreRelease = 0x1D70, kDepthClampControl = 0x1D78, kMultisampleControl = 0x1D7C, kZetaCompressEnable = 0x1D80, kOccludeCullEnable = 0x1D84,
    kZetaClearValue = 0x1D8C, kColorClearValue = 0x1D90, kClear = 0x1D94,
    kClearRectX = 0x1D98, kClearRectY = 0x1D9C,
    // shader stages
    kFinalConstant0 = 0x1E20, kFinalConstant1 = 0x1E24, kBackSpecularParameters = 0x1E28 /* [6] */, kCombinerColorOut = 0x1E40 /* [8] */, kCombinerControl = 0x1E60, kShadowSlope = 0x1E68,
    kShadowFunction = 0x1E6C, kStagePrograms = 0x1E70, kDotMapping = 0x1E74, kStageInputs = 0x1E78, kProgramRunData = 0x1E80 /* [4] */, kProgramRun = 0x1E90, kVertexMode = 0x1E94,
    kProgramWritesConstants = 0x1E98, kProgramLoad = 0x1E9C, kProgramStart = 0x1EA0, kConstantLoad = 0x1EA4,
    kMethodEnd = 0x2000,
};

// What the front end does with a method besides remembering its last parameter. methods.cpp has the table.
enum class MethodKind : uint8_t {
    Unknown,                                                        // remembered as well, and named once in the log
    State,                                                          // remembered: whoever draws reads it
    Nop, WaitIdle, FlipCounter, FlipIncrement, FlipStall, SemaphoreRelease, ReportClear, ReportGet, Clear, ClearValue,
    Dma, Mirrored /* also a row of the constants */, ProgramData, ProgramLoad, ConstantData, ConstantLoad, ProgramRun,
    VertexData, BeginEnd, Elements16, Element32, DrawArrays, InlineArray,
};
MethodKind method_kind(uint32_t method);

// The fixed function keeps its matrices and a few vectors in rows of the constant memory. Where a method that loads one goes: 4 * row + component; -1 for the others.
int constant_of_method(uint32_t method);
// And back: the method behind a component of a row, or 0.
uint32_t method_of_constant(uint32_t row, uint32_t component);

}  // namespace nue::legacy::xbox::gfx
