// The constant buffer: every number that a fragment shader may read, for the present state. What each row is says layout.hpp.
#include "interface.hpp"

#include "fragment/layout.hpp"
#include "fragment/texture_view.hpp"

namespace nue::legacy::xbox::gfx {
namespace {

using Vector = std::array<float, 4>;

float byte_of(uint32_t word, unsigned shift) { return float(word >> shift & 0xFF); }
Vector bytes(uint32_t argb) { return {byte_of(argb, 16), byte_of(argb, 8), byte_of(argb, 0), byte_of(argb, 24)}; }
Vector color(uint32_t argb) {
    Vector v = bytes(argb);
    for (float& c : v) c /= 255.0f;
    return v;
}

void fill_stage(const KelvinState& s, uint32_t n, Vector* row) {
    using namespace frag;
    const uint32_t format = texture_format(s.texture(n, kTextureFormat)), at = 0x40 * n;
    const std::array<uint32_t, 3> stored = stored_size(s, n), size = logical_size(s, n);
    row[kStageScale] = {1, 1, 1, 0};
    row[kStageOffset] = {};
    const bool border = has_border(s, n);
    const uint32_t axes = (s.texture(n, kTextureFormat) >> 4 & 15) == 3 ? 3 : 2;
    for (uint32_t axis = 0; axis < axes; ++axis) {
        if (is_linear(format)) row[kStageScale][axis] = 1.0f / float(stored[axis]);
        else if (border && stored[axis] > 1) {
            row[kStageScale][axis] = float(size[axis]) / float(stored[axis]);
            row[kStageOffset][axis] = 4.0f / float(stored[axis]);
        }
    }
    row[kStageSize] = {float(stored[0]), float(stored[1]), 1.0f / float(stored[0]), 1.0f / float(stored[1])};
    row[kStageKey] = bytes(s.get(kColorKey + 4 * n));
    row[kStageKeyWeight] = {1, 1, 1, has_alpha(format) ? 1.0f : 0.0f};
    for (uint32_t i = 0; i < 4; ++i) {
        row[kStageBump][i] = s.getf(kTextureBumpMatrix + at + 4 * i);
        row[kStageClip][i] = float(s.bits(kClipPlaneMode, 4 * n + i, 1));
    }
    row[kStageNumbers] = {s.getf(kTextureBumpScale + at), s.getf(kTextureBumpOffset + at), depth_maximum(format), 0};
}

}  // namespace

void fragment_constants(const KelvinState& s, const TargetSize& target, Constants& out) {
    using namespace frag;
    out.assign(kRows, Vector{});
    for (uint32_t n = 0; n < 8; ++n) {
        out[kRowCombiner + 2 * n] = color(s.get(kCombinerConstant0 + (s.bits(kCombinerControl, 12, 1) ? 4 * n : 0)));
        out[kRowCombiner + 2 * n + 1] = color(s.get(kCombinerConstant1 + (s.bits(kCombinerControl, 16, 1) ? 4 * n : 0)));
    }
    out[kRowFinal] = color(s.get(kFinalConstant0));
    out[kRowFinal + 1] = color(s.get(kFinalConstant1));
    // The fog colour is the one word with red in its lowest byte.
    const Vector fog = color(s.get(kFogColor));
    out[kRowFogColor] = {fog[2], fog[1], fog[0], fog[3]};
    out[kRowFogCurve] = {s.getf(kFogParameters), s.getf(kFogParameters + 4), 0, 0};
    out[kRowFinish] = {byte_of(s.get(kAlphaReference), 0), target.depth_maximum > 0 ? target.depth_maximum : 1.0f, 0, 0};
    out[kRowEye] = {s.getf(kEyeVector), s.getf(kEyeVector + 4), s.getf(kEyeVector + 8), 0};
    for (uint32_t n = 0; n < 4; ++n) fill_stage(s, n, &out[kRowStage + n * kRowsOfStage]);
}

}  // namespace nue::legacy::xbox::gfx
