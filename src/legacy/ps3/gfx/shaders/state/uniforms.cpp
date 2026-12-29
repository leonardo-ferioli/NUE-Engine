// The registers that shaders take as numbers.
#include "nue_legacy/ps3/gfx/shaders.hpp"
#include "shaders/state/registers.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace nue::legacy::ps3::rsx {
using namespace shaders;

namespace {
float half(uint32_t h) {
    const uint32_t exponent = h >> 10 & 31, mantissa = h & 1023;
    float v = 0;
    if (exponent == 31) v = std::bit_cast<float>(0x7F800000u | mantissa << 13);
    else if (exponent) v = std::bit_cast<float>((exponent + 112) << 23 | mantissa << 13);
    else v = std::ldexp(float(mantissa), -24);
    return h & 0x8000 ? -v : v;
}
}  // namespace

void read_uniforms(const State& state, uint32_t width, uint32_t height, VertexUniforms& u) {
    const auto number = [&](uint32_t method) { return std::bit_cast<float>(state[method]); };
    std::memcpy(u.constants, state.constants.data(), sizeof u.constants);

    // The console: pixel = clip.xy / clip.w * scale + offset, counted from the upper left corner; depth the same way, from 0 to 1. The host: x and y from -1 to 1, y up.
    const float across = 2.0f / float(std::max(width, 1u)), down = 2.0f / float(std::max(height, 1u));
    const float scale[4] = {number(kViewportScale) * across, -number(kViewportScale + 4) * down, number(kViewportScale + 8), 1};
    const float offset[4] = {number(kViewportOffset) * across - 1, 1 - number(kViewportOffset + 4) * down, number(kViewportOffset + 8), 0};
    std::memcpy(u.position_scale, scale, sizeof scale);
    std::memcpy(u.position_offset, offset, sizeof offset);

    for (uint32_t n = 0; n < 6; ++n) {                                           // four bits each: 1 keeps what lies below 0, 2 what does not
        const uint32_t control = state[kClipControl] >> (n * 4) & 15;
        u.clip_scale[n] = control & 2 ? 1.0f : control & 1 ? -1.0f : 0.0f;
        u.clip_offset[n] = control & 3 ? 0.0f : 1.0f;
    }
    u.point_size = number(kPointSize);
    u.branch_bits = state[kBranchBits];
}

void read_uniforms(const State& state, FragmentUniforms& u) {
    u.fog[0] = std::bit_cast<float>(state[kFogParameters]);
    u.fog[1] = std::bit_cast<float>(state[kFogParameters + 4]);
    const uint32_t reference = state[kAlphaReference];                           // written in the format of the target
    u.alpha_reference = holds_floats(state[kSurfaceFormat]) ? half(reference & 0xFFFF) : float(reference & 0xFF) / 255.0f;
}

}  // namespace nue::legacy::ps3::rsx
