// The numbers of the vertex shader, from the registers of the transform unit; and what goes with the shader outside of it: vertex layout and viewport.
#include "nue_legacy/dol/gfx/shader.hpp"
#include "nue_legacy/dol/gfx/vertex.hpp"
#include "shaders/fields.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace nue::legacy::dol::gx {
using namespace shaders;

namespace {

constexpr float kDepths = 16777216.0f;                              // 24 bits

struct ViewportRegisters {
    float width, height, depth, x, y, last;     // halves of the size, the height negative when y goes up; the middle, with 342 added; the depth at the far plane
    explicit ViewportRegisters(const State& s)
        : width(State::number(s.xf_register(0x101A))), height(State::number(s.xf_register(0x101B))), depth(State::number(s.xf_register(0x101C))),
          x(State::number(s.xf_register(0x101D))), y(State::number(s.xf_register(0x101E))), last(State::number(s.xf_register(0x101F))) {}
};
struct DepthRange { float at_near, at_far; };                       // what the host's viewport can take of it
DepthRange depth_range(const ViewportRegisters& v) {
    const auto within = [](float d) { return d > 0 ? std::min(d, 1.0f) : 0.0f; };
    return {within((v.last - v.depth) / kDepths), within(v.last / kDepths)};
}

void color(uint32_t rgba, float (&out)[4]) {
    for (uint32_t i = 0; i < 4; ++i) out[i] = float(bits(rgba, 24 - 8 * i, 8));
}
float finite(float v) { return std::isnan(v) ? 0.0f : std::isinf(v) ? std::copysign(1.0f, v) : v; }

}  // namespace

void fill(const State& state, VertexUniforms& out) {
    out = {};
    const auto xf = [&](uint32_t address) { return State::number(state.xf_register(address)); };
    const ViewportRegisters v(state);

    // Perspective: x = p0 x + p1 z, y = p2 y + p3 z, w = -z. Orthographic: x = p0 x + p1, y = p2 y + p3, w = 1. Both: z = p4 z + p5, from -w at the near plane to 0
    // at the far one. A viewport of negative width, or of positive height, mirrors the picture: hosts have none, so it is done here.
    const bool orthographic = bits(state.xf_register(0x1026), 0, 1) != 0;
    const float x = v.width < 0 ? -1.0f : 1.0f, y = v.height > 0 ? -1.0f : 1.0f;
    auto& p = out.projection;
    p[0][0] = x * xf(0x1020);
    p[0][orthographic ? 3 : 2] = x * xf(0x1021);
    p[1][1] = y * xf(0x1022);
    p[1][orthographic ? 3 : 2] = y * xf(0x1023);
    p[2][2] = xf(0x1024);
    p[2][3] = xf(0x1025);
    p[3][orthographic ? 3 : 2] = orthographic ? 1.0f : -1.0f;

    // The console looks at a pixel 7/12 of the way across and down, a host in its middle: the picture moves by the twelfth between them, to the left and up.
    out.viewport[0] = v.width != 0 ? -1.0f / 12.0f / std::fabs(v.width) : 0.0f;
    out.viewport[1] = v.height != 0 ? 1.0f / 12.0f / std::fabs(v.height) : 0.0f;
    // Depth d = far + depth * z/w in units of 2^-24. The host's viewport makes near + (far - near) * z'/w of what the shader gives: with both within 0..1 that is z' = z + w.
    // A game may ask for more than the depth buffer holds (a range moved away as a bias); z' takes up the difference then.
    const DepthRange range = depth_range(v);
    const float span = range.at_far - range.at_near;
    const float scale = span != 0 ? v.depth / kDepths / span : 1.0f, offset = span != 0 ? (v.last / kDepths - range.at_near) / span : 1.0f;
    // What a game draws exactly on the near plane must not be clipped for the last bit of a sum: that plane lies two units of 2^-24 further out.
    out.viewport[2] = scale * (1.0f - 1e-7f);
    out.viewport[3] = offset;

    std::memcpy(out.position_matrices, state.position_matrices.data(), sizeof out.position_matrices);
    std::memcpy(out.post_matrices, state.post_matrices.data(), sizeof out.post_matrices);
    static_assert(sizeof out.position_matrices == sizeof state.position_matrices && sizeof out.post_matrices == sizeof state.post_matrices);
    for (uint32_t row = 0; row < 32; ++row) std::memcpy(out.normal_matrices[row], &state.normal_matrices[3 * row], 3 * sizeof(float));

    for (uint32_t l = 0; l < 8; ++l) {
        const uint32_t* const from = &state.lights[16 * l];         // three words that nothing reads, the colour, then four times three numbers
        auto& light = out.lights[l];
        color(from[3], light[0]);
        for (uint32_t part = 0; part < 4; ++part) std::memcpy(light[1 + part], from + 4 + 3 * part, 3 * sizeof(float));
        float (&direction)[4] = light[4];
        const double length = std::sqrt(double(direction[0]) * direction[0] + double(direction[1]) * direction[1] + double(direction[2]) * direction[2]);
        for (uint32_t i = 0; i < 3; ++i) direction[i] = finite(float(direction[i] / length));
    }
    for (uint32_t c = 0; c < 2; ++c) {
        color(state.xf_register(0x100A + c), out.ambient[c]);
        color(state.xf_register(0x100C + c), out.material[c]);
    }
}

std::span<const d3d11x::Attribute> vertex_layout() {
    using d3d11x::Format;
    constexpr Format kUint2 = Format(17);                           // R32G32_UINT
    const auto at = [](uint32_t location, Format format, size_t offset) { return d3d11x::Attribute{location, format, 0, uint32_t(offset), false, 0}; };
    static const std::array<d3d11x::Attribute, 16> kLayout{
        at(0, Format::R32G32B32_FLOAT, offsetof(Vertex, position)), at(1, Format::R32_UINT, offsetof(Vertex, matrices)), at(2, kUint2, offsetof(Vertex, matrices_more)),
        at(3, Format::R32G32B32_FLOAT, offsetof(Vertex, normal)), at(4, Format::R32G32B32_FLOAT, offsetof(Vertex, binormal)), at(5, Format::R32G32B32_FLOAT, offsetof(Vertex, tangent)),
        at(6, Format::R8G8B8A8_UNORM, offsetof(Vertex, color)), at(7, Format::R8G8B8A8_UNORM, offsetof(Vertex, color) + 4),
        at(8, Format::R32G32_FLOAT, offsetof(Vertex, texture)), at(9, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 8), at(10, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 16),
        at(11, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 24), at(12, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 32), at(13, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 40),
        at(14, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 48), at(15, Format::R32G32_FLOAT, offsetof(Vertex, texture) + 56)};
    return kLayout;
}

d3d11x::Viewport host_viewport(const State& state) {
    const ViewportRegisters v(state);
    const float width = std::fabs(v.width), height = std::fabs(v.height);
    const uint32_t offset = state.bp[0x59];                         // of the scissor, halved: x and y, 9 bits each; it has the 342 in it as well
    const DepthRange range = depth_range(v);
    return {v.x - width - float(2 * bits(offset, 0, 9)), v.y - height - float(2 * bits(offset, 10, 9)), 2 * width, 2 * height, range.at_near, range.at_far};
}

}  // namespace nue::legacy::dol::gx
