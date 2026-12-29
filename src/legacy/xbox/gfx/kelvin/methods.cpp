// Which methods the 3D class has, and which rows of the constant memory the fixed function's matrices lie in. Rows: facts read in emulators and homebrew; the SDK's own
// vertex programs depend on two of them (the viewport's scale and offset, rows 0x3A and 0x3B).
#include "kelvin/methods.hpp"

#include <array>

namespace nue::legacy::xbox::gfx {
namespace {

struct Span { uint32_t first, words; MethodKind kind = MethodKind::State; uint32_t repeats = 1, stride = 0; };
using K = MethodKind;

constexpr Span kSpans[] = {
    {kNop, 1, K::Nop}, {kWaitIdle, 1, K::WaitIdle}, {kFlipRead, 3, K::FlipCounter}, {kFlipIncrement, 1, K::FlipIncrement}, {kFlipStall, 1, K::FlipStall},
    {kDmaNotify, 3, K::Dma}, {kDmaState, 7, K::Dma},
    {kClipX, 6}, {kCombinerAlphaIn, 8}, {kFinalCombiner0, 9}, {kWindowClipType, 1}, {kWindowClipX, 16},
    {kAlphaTestEnable, 48}, {kTexGen, 16}, {kTextureMatrixEnable, 4}, {kPointSize, 1},
    {kProjection, 16, K::Mirrored}, {kModelView, 64, K::Mirrored}, {kInverseModelView, 64, K::Mirrored}, {kComposite, 16, K::Mirrored}, {kTextureMatrix, 64, K::Mirrored},
    {kTexGenPlane, 64, K::Mirrored}, {kFogParameters, 4}, {kFogPlane, 4, K::Mirrored}, {kSpecularParameters, 6}, {kSwathWidth, 2}, {kSceneAmbient, 3},
    {kViewportOffset, 4, K::Mirrored}, {kPointParameters, 8}, {kEyePosition, 4, K::Mirrored}, {kCombinerConstant0, 36}, {kViewportScale, 4, K::Mirrored},
    {kProgramData, 32, K::ProgramData}, {kConstantData, 32, K::ConstantData},
    {kBackLight, 9, K::State, 8, 0x40}, {kLightAmbient, 29, K::State, 8, 0x80},
    {kPolygonStippleEnable, 33},
    {kVertex3f, 3, K::VertexData}, {kVertex4f, 4, K::VertexData}, {kNormal3f, 3, K::VertexData}, {kNormal3s, 2, K::VertexData},
    {kDiffuse4f, 4, K::VertexData}, {kDiffuse3f, 4, K::VertexData}, {kSpecular4f, 4, K::VertexData}, {kSpecular3f, 4, K::VertexData},
    {kTexCoord0_2f, 3, K::VertexData}, {kTexCoord0_4f, 6, K::VertexData}, {kTexCoord1_2f, 3, K::VertexData}, {kTexCoord1_4f, 6, K::VertexData},
    {kTexCoord2_2f, 3, K::VertexData}, {kTexCoord2_4f, 6, K::VertexData}, {kTexCoord3_2f, 3, K::VertexData}, {kTexCoord3_4f, 6, K::VertexData},
    {kFogCoord, 2, K::VertexData}, {kWeight2f, 2, K::VertexData}, {kWeight3f, 3, K::VertexData}, {kEdgeFlag, 1}, {kWeight4f, 4, K::VertexData}, {kVertexCacheInvalidate, 1},
    {kVertexArrayOffset, 32}, {kBackSceneAmbient, 7}, {kLogicOpEnable, 3}, {kReportClear, 1, K::ReportClear}, {kPixelCountEnable, 1}, {kReportGet, 1, K::ReportGet},
    {kEyeDirection, 3}, {kClipPlaneMode, 1}, {kBeginEnd, 1, K::BeginEnd}, {kElements16, 1, K::Elements16}, {kElement32, 1, K::Element32}, {kDrawArrays, 1, K::DrawArrays},
    {kInlineArray, 1, K::InlineArray}, {kEyeVector, 3},
    {kAttribute2f, 32, K::VertexData}, {kAttribute2s, 16, K::VertexData}, {kAttribute4ub, 16, K::VertexData}, {kAttribute4s, 32, K::VertexData}, {kAttribute4f, 64, K::VertexData},
    {kTextureOffset, 6, K::State, 4, 0x40}, {kTextureImageRect, 9, K::State, 4, 0x40},
    {kSemaphoreOffset, 1}, {kSemaphoreRelease, 1, K::SemaphoreRelease}, {kDepthClampControl, 4}, {kZetaClearValue, 2, K::ClearValue}, {kClear, 1, K::Clear}, {kClearRectX, 2},
    {kFinalConstant0, 17}, {kShadowSlope, 5}, {kProgramRunData, 4}, {kProgramRun, 1, K::ProgramRun}, {kVertexMode, 2}, {kProgramLoad, 1, K::ProgramLoad},
    {kProgramStart, 1}, {kConstantLoad, 1, K::ConstantLoad},
};

constexpr std::array<MethodKind, kMethodEnd / 4> make_kinds() {
    std::array<MethodKind, kMethodEnd / 4> kinds{};
    for (const Span& s : kSpans)
        for (uint32_t r = 0; r < s.repeats; ++r)
            for (uint32_t n = 0; n < s.words; ++n) kinds[(s.first + r * s.stride) / 4 + n] = s.kind;
    return kinds;
}
constexpr auto kKinds = make_kinds();

struct Rows { uint32_t method, rows, row; };
constexpr Rows kRows[] = {
    {kComposite, 4, 0x00}, {kProjection, 4, 0x04},
    {kModelView + 0x00, 4, 0x08}, {kModelView + 0x40, 4, 0x10}, {kModelView + 0x80, 4, 0x18}, {kModelView + 0xC0, 4, 0x20},
    {kInverseModelView + 0x00, 4, 0x0C}, {kInverseModelView + 0x40, 4, 0x14}, {kInverseModelView + 0x80, 4, 0x1C}, {kInverseModelView + 0xC0, 4, 0x24},
    {kEyePosition, 1, 0x38}, {kFogPlane, 1, 0x39}, {kViewportScale, 1, 0x3A}, {kViewportOffset, 1, 0x3B},
    {kTexGenPlane + 0x00, 4, 0x40}, {kTexGenPlane + 0x40, 4, 0x48}, {kTexGenPlane + 0x80, 4, 0x50}, {kTexGenPlane + 0xC0, 4, 0x58},
    {kTextureMatrix + 0x00, 4, 0x44}, {kTextureMatrix + 0x40, 4, 0x4C}, {kTextureMatrix + 0x80, 4, 0x54}, {kTextureMatrix + 0xC0, 4, 0x5C},
};

constexpr std::array<uint16_t, 192> make_methods_of_rows() {
    std::array<uint16_t, 192> methods{};
    for (const Rows& r : kRows)
        for (uint32_t n = 0; n < r.rows; ++n) methods[r.row + n] = uint16_t(r.method + 16 * n);
    return methods;
}
constexpr auto kMethodsOfRows = make_methods_of_rows();

constexpr std::array<int16_t, kMethodEnd / 4> make_constants() {
    std::array<int16_t, kMethodEnd / 4> constants{};
    for (int16_t& c : constants) c = -1;
    for (const Rows& r : kRows)
        for (uint32_t n = 0; n < r.rows * 4; ++n) constants[r.method / 4 + n] = int16_t(r.row * 4 + n);
    return constants;
}
constexpr auto kConstants = make_constants();

}  // namespace

MethodKind method_kind(uint32_t method) { return method < kMethodEnd ? kKinds[method / 4] : MethodKind::Unknown; }
int constant_of_method(uint32_t method) { return method < kMethodEnd ? kConstants[method / 4] : -1; }
uint32_t method_of_constant(uint32_t row, uint32_t component) { return row < kMethodsOfRows.size() && kMethodsOfRows[row] ? kMethodsOfRows[row] + 4 * component : 0; }

}  // namespace nue::legacy::xbox::gfx
