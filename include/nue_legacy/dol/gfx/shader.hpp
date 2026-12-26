// The fixed pipeline of the console as shaders: transform, lights and texture coordinates in the vertex shader, TEV, indirect textures, alpha test and fog in the
// pixel shader. One pair for each different set-up, made when it is first seen; numbers that change from draw to draw are uniforms.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/dol/gfx/state.hpp"

#include <array>
#include <compare>

namespace nue::legacy::dol::gx {

struct VertexKey {                              // what of the state is built into the code: everything else is in VertexUniforms
    uint32_t attributes = 0;                    // which ones the draw carries
    uint32_t color_count = 0, texgen_count = 0;
    std::array<uint32_t, 4> channel{};          // XF 0x100E-0x1011
    std::array<uint32_t, 8> texgen{}, post{};   // XF 0x1040, 0x1050 + n
    bool dual = false;
    auto operator<=>(const VertexKey&) const = default;
};
struct PixelKey {
    uint32_t general = 0;                       // BP 0x00: stages, coordinates, colours, indirect stages
    std::array<uint32_t, 16> color{}, alpha{};  // 0xC0
    std::array<uint32_t, 8> order{}, konst{};   // 0x28, 0xF6
    std::array<uint32_t, 16> indirect{};        // 0x10
    uint32_t indirect_order = 0, indirect_scale[2] = {};
    uint32_t alpha_test = 0, fog = 0, z_texture = 0, pixel_format = 0, early_depth = 0, destination_alpha = 0;
    auto operator<=>(const PixelKey&) const = default;
};
struct alignas(16) VertexUniforms {
    float projection[4][4];
    float viewport[4];                          // half pixel and depth range corrections
    float position_matrices[64][4], normal_matrices[32][4], post_matrices[64][4];
    float lights[8][5][4];                      // colour, cosine attenuation, distance attenuation, position, direction
    float ambient[2][4], material[2][4];
};
struct alignas(16) PixelUniforms {
    int32_t registers[4][4], constants[4][4];   // TEV registers are 11 bits with sign, constants 8 bits
    float texture_size[8][4];                   // width, height, and their inverses
    int32_t coordinate_scale[8][4];
    int32_t indirect_matrix[3][2][4];
    float fog_color[4], fog[4];                 // a, b, c, and the range adjustment's centre
    int32_t alpha_reference[4], z_bias[4];
};

VertexKey vertex_key(const State& state, uint32_t attributes);
PixelKey pixel_key(const State& state);
void fill(const State& state, VertexUniforms& out);
void fill(const State& state, PixelUniforms& out);

// SPIR-V with the bindings the renderer uses: uniform buffer at slot 0 of each stage, textures and samplers 0-7 of the pixel stage. TEV works in integers.
d3d11x::TranslatedShader make_vertex_shader(const VertexKey& key);
d3d11x::TranslatedShader make_pixel_shader(const PixelKey& key);

}  // namespace nue::legacy::dol::gx
