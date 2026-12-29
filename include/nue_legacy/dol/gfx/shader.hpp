// The fixed pipeline of the console as shaders: transform, lights and texture coordinates in the vertex shader, TEV, indirect textures, alpha test and fog in the
// pixel shader. One pair for each different set-up, made when it is first seen; numbers that change from draw to draw are uniforms.
//
//   const VertexKey vk = vertex_key(state, drawn_attributes(state, draw.format));   // ordered: a std::map from keys to shaders
//   const PixelKey pk = pixel_key(state);
//   gpu.create_shader(id, make_vertex_shader(vk), {});                              // when the key is new
//   VertexUniforms vu; fill(state, vu);                                             // the whole buffer at b0 of the vertex stage; PixelUniforms at b0 of the pixel stage
//   gpu.create_layout(id, vertex_layout());                                         // one for all
//   pipeline.viewports[0] = host_viewport(state);
//
// Inputs of the vertex shader, for gx::Vertex (vertex_layout() is this table; TranslatedShader::inputs has the ones that a shader reads):
//
//   location | semantic    | member            | type
//   0        | POSITION0   | position          | float3
//   1        | MATRICES0   | matrices          | uint
//   2        | MATRICES1   | matrices_more     | uint2
//   3        | NORMAL0     | normal            | float3
//   4        | BINORMAL0   | binormal          | float3, the second vector of the stream (source row 3 of texture coordinates)
//   5        | TANGENT0    | tangent           | float3, the third one (source row 4)
//   6, 7     | COLOR0, 1   | color             | four bytes, 0 to 1
//   8 to 15  | TEXCOORD0-7 | texture           | float2
//
// Between the stages: 0 and 1 the lit colours (0 to 1), 2 to 9 the texture coordinates (s, t, q). The position is Direct3D's: y goes up, the near plane is 0 and the far
// plane 1. The depth buffer holds the console's 24-bit number divided by 2^24.
//
// Outputs of the pixel shader: location 0 the colour; with PixelKey::destination_alpha == 2 also location 0, index 1 (a second source for blending): the alpha that blends,
// while the first one's is the alpha that is written.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/d3d11x/types.hpp"
#include "nue_legacy/dol/gfx/state.hpp"

#include <array>
#include <compare>
#include <span>

namespace nue::legacy::dol::gx {

enum VertexAttribute : uint32_t {               // bits of VertexKey::attributes; the position is always there
    kHasNormal = 1, kHasTangents = 2 /* the second and third normal */, kHasColor0 = 4, kHasColor1 = 8, kHasTexture0 = 16 /* << n */,
};
uint32_t drawn_attributes(const State& state, uint32_t format);     // of a draw in this vertex format (0-7)

struct VertexKey {                              // what of the state is built into the code: everything else is in VertexUniforms
    uint32_t attributes = 0;                    // which ones the draw carries, of those that the shader asks about
    uint32_t color_count = 0, texgen_count = 0;
    std::array<uint32_t, 4> channel{};          // XF 0x100E-0x1011
    std::array<uint32_t, 8> texgen{}, post{};   // XF 0x1040, 0x1050 + n
    bool dual = false;
    uint32_t passed = 0;                        // coordinates that pixel shaders of this state may read (BP 0x00): the vertex shader writes them, 0 beyond its own
    auto operator<=>(const VertexKey&) const = default;
};
// Registers as they are, without the bits that make no difference: what no stage reads is 0.
struct PixelKey {
    uint32_t general = 0;                       // BP 0x00: stages, and how many coordinates and indirect stages are read
    std::array<uint32_t, 16> color{}, alpha{};  // 0xC0
    std::array<uint32_t, 8> order{}, konst{};   // 0x28, 0xF6
    std::array<uint32_t, 16> indirect{};        // 0x10
    uint32_t indirect_order = 0, indirect_scale[2] = {};
    uint32_t alpha_test = 0;                    // 0xF3 without the references
    uint32_t fog = 0;                           // 0xF1, type and projection; bit 10: with the range adjustment of 0xE8
    uint32_t z_texture = 0;                     // 0xF5; bit 4: the result goes into the depth buffer, otherwise only the fog has it
    uint32_t pixel_format = 0;                  // bit 0: six bits per channel; bit 1: dithered
    uint32_t early_depth = 0;                   // 1: depth is tested and written before the alpha test throws the pixel away (0x43)
    // 0: the colour's alpha is written. 1: the constant one (0x42), and nothing blends by the colour's. 2: the constant one, and the second output has the alpha to blend
    // by. A renderer without a second source turns 2 into 0 or 1 before it makes the shader.
    uint32_t destination_alpha = 0;
    auto operator<=>(const PixelKey&) const = default;
};
struct alignas(16) VertexUniforms {
    float projection[4][4];
    // Added to x and y, times w: the console samples pixels at 7/12, a host at 1/2 (a renderer that draws n times larger divides these two by n). Then the factors of
    // z and w that make the depth.
    float viewport[4];
    float position_matrices[64][4], normal_matrices[32][4], post_matrices[64][4];
    float lights[8][5][4];                      // colour (0 to 255), cosine attenuation, distance attenuation, position, direction
    float ambient[2][4], material[2][4];        // 0 to 255
};
struct alignas(16) PixelUniforms {
    int32_t registers[4][4], constants[4][4];   // r, g, b, a. TEV registers (previous, 0, 1, 2) are 11 bits with sign, constants 8 bits
    float texture_size[8][4];                   // width, height, and their inverses
    int32_t coordinate_scale[8][4];             // texels across and down that a coordinate of 1 stands for
    int32_t indirect_matrix[3][2][4];           // two rows of three; then how far the product is shifted to the right (to the left when negative)
    float fog_color[4], fog[4];                 // r, g, b in 0 to 255; a, b, c, and the range adjustment's centre in pixels
    int32_t alpha_reference[4], z_bias[4];      // the two references, the constant destination alpha; the Z texture's bias, the shift of fog's b
    float fog_range[3][4];                      // factors of the range adjustment, ten of them
    float target[4];                            // 1 / half of the viewport's width; then pixels of the console per pixel of the target, across and down: fill() writes 1,
};                                              // a renderer that draws larger changes them

VertexKey vertex_key(const State& state, uint32_t attributes);
PixelKey pixel_key(const State& state);
void fill(const State& state, VertexUniforms& out);
void fill(const State& state, PixelUniforms& out);

// SPIR-V with the bindings the renderer uses: uniform buffer at slot 0 of each stage, textures and samplers 0-7 of the pixel stage. TEV works in integers.
d3d11x::TranslatedShader make_vertex_shader(const VertexKey& key);
d3d11x::TranslatedShader make_pixel_shader(const PixelKey& key);

// What belongs to the vertex shader outside of it: how gx::Vertex lies in a vertex buffer at slot 0, and the viewport in pixels of the embedded frame buffer (with the
// 342 and the scissor's offset taken off). A mirrored viewport is in the projection matrix already, so that the size here is never negative. The depths are within 0
// and 1, the first one may be the larger; what a game wants beyond is in VertexUniforms::viewport.
std::span<const d3d11x::Attribute> vertex_layout();
d3d11x::Viewport host_viewport(const State& state);

}  // namespace nue::legacy::dol::gx
