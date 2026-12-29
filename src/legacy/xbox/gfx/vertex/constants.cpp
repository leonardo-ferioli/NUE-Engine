// The constant buffer: every number that a vertex shader may read, for the present state. What each row is says layout.hpp.
#include "interface.hpp"
#include "vertex/layout.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::xbox::gfx {
namespace {

using Vector = std::array<float, 4>;
constexpr float kMostPoint = 63.875f;                               // pixels: the register has 9 bits, in eighths

Vector vector_at(const KelvinState& s, uint32_t method, float w = 0) { return {s.getf(method), s.getf(method + 4), s.getf(method + 8), w}; }

// The chip brings the direction to length 1 for every vertex. It is the same each time, so it is done here.
Vector direction_at(const KelvinState& s, uint32_t method) {
    Vector v = vector_at(s, method);
    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (length > 0) for (float& c : v) c /= length;
    return v;
}

void fill_light(const KelvinState& s, uint32_t n, Vector* row) {
    using namespace vtx;
    const uint32_t light = 0x80 * n, back = kBackLight + 0x40 * n;
    row[kLightRowAmbient] = vector_at(s, kLightAmbient + light);
    row[kLightRowDiffuse] = vector_at(s, kLightDiffuse + light);
    row[kLightRowSpecular] = vector_at(s, kLightSpecular + light);
    row[kLightRowBackAmbient] = vector_at(s, back);
    row[kLightRowBackDiffuse] = vector_at(s, back + 12);
    row[kLightRowBackSpecular] = vector_at(s, back + 24);
    row[kLightRowHalf] = vector_at(s, kLightHalfVector + light);
    row[kLightRowDirection] = direction_at(s, kLightDirection + light);
    row[kLightRowPosition] = vector_at(s, kLightPosition + light, s.getf(kLightRange + light));
    row[kLightRowAttenuation] = vector_at(s, kLightAttenuation + light);
    row[kLightRowSpotDirection] = vector_at(s, kLightSpotDirection + light, s.getf(kLightSpotDirection + light + 12));
    row[kLightRowSpotFalloff] = vector_at(s, kLightSpotFalloff + light);
}

}  // namespace

void vertex_constants(const KelvinState& s, const TargetSize& target, Constants& out) {
    using namespace vtx;
    out.assign(kRowsOfFixed, Vector{});
    std::copy(s.constants.begin(), s.constants.end(), out.begin() + kRowConstants);
    std::copy(s.attribute.begin(), s.attribute.end(), out.begin() + kRowAttributes);
    out[kRowTarget] = {2.0f / float(std::max(target.width, 1u)), 2.0f / float(std::max(target.height, 1u)), target.depth_maximum > 0 ? 1.0f / target.depth_maximum : 1.0f, 0};
    out[kRowFog] = vector_at(s, kFogParameters);
    out[kRowPointSize] = {std::max(1.0f, std::min(float(s.get(kPointSize)) / 8.0f, kMostPoint)), 0, 0, 0};

    // Three factors, the difference between the greatest and the least size, and the last two: what is added before and after it multiplies.
    const auto point = [&](uint32_t n) { return s.getf(kPointParameters + 4 * n); };
    const float least = std::min(point(7), kMostPoint);
    out[kRowPointCurve] = {point(0), point(1), point(2), point(3)};
    out[kRowPointLimits] = {point(6), point(7), least, std::min(point(3) + least, kMostPoint)};

    out[kRowSceneAmbient] = vector_at(s, kSceneAmbient, s.getf(kMaterialAlpha));
    out[kRowEmission] = vector_at(s, kMaterialEmission);
    out[kRowBackSceneAmbient] = vector_at(s, kBackSceneAmbient, s.getf(kBackMaterialAlpha));
    out[kRowBackEmission] = vector_at(s, kBackMaterialEmission);
    out[kRowSpecular] = vector_at(s, kSpecularParameters);          // the second three belong to half the power; what the chip does with them is not known
    out[kRowBackSpecular] = vector_at(s, kBackSpecularParameters);
    for (uint32_t n = 0; n < 8; ++n) fill_light(s, n, &out[kRowLights + kLightRows * n]);
}

}  // namespace nue::legacy::xbox::gfx
