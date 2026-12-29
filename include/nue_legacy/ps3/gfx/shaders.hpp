// The RSX's own programs -> SPIR-V. A vertex program is 128-bit words sent through the FIFO; a fragment program lies in the RSX's memory with its constants between
// the instructions, where the game changes them: they are found here and become uniforms.
//
//   VertexKey vk;   read_key(state, vk);                                  // the program out of the instruction memory, and what of the registers changes the code
//   FragmentKey fk; read_key(state, points, fk);
//   FragmentSource source; scan_fragment_program(memory, source, fk.program);
//   Translated v = translate_vertex(vk), f = translate_fragment(fk, source);          // error: empty, or what the program does that is not known
//   VertexUniforms vu;   read_uniforms(state, width, height, vu);          // each draw; attributes[] is the caller's
//   FragmentUniforms fu; read_uniforms(state, fu);                         // then units[], the caller's, and behind it the constants:
//   read_fragment_constants(memory, source, constants);
//
// An attribute that comes from an array is the vertex shader's input at the location of its number, "ATTRIBUTE" with that number as its index.
// The modules are what legacy_d3d11x's Gpu::create_shader takes: Direct3D's clip space (y up, z from 0 to w), textures and samplers apart, slot = unit, dense bindings.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/ps3/gfx/rsx.hpp"

#include <array>
#include <compare>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ps3::rsx {

// What a texture unit is to the code, one byte each in the keys. 0 is a plain texture of two dimensions.
enum TextureClass : uint8_t {
    kTexture2D = 0, kTexture1D = 1, kTextureCube = 2, kTexture3D = 3,                         // the low two bits
    kTextureCompare = 4,                             // a depth that the unit compares: the sampler does it, all four components are the result
    kTextureTexels = 8,                              // coordinates in texels: they are multiplied by units[].scale
    kTextureRemap = 16,                              // the remap word of units[].control is carried out here, after the filter
    kTextureConvert = 32,                            // its bits for gamma and for 2x - 1 as well
    kTextureAlphaKill = 64,                          // a texel whose alpha is 0 drops the pixel
    kTextureDepthBytes = 128,                        // the host's texture holds a depth and the game reads the bytes of 24 bits of depth and 8 of stencil as A8R8G8B8
};

struct VertexKey {                                   // what is built into the code besides the program
    std::vector<std::array<uint32_t, 4>> program;    // slots of the instruction memory from `first` on; the ones that no way leads to are zero
    uint32_t start = 0, output_mask = 0, inputs = 0; // start: the slot of the first instruction. output_mask: 0x1FF4. inputs: attributes 0-15 that come from arrays; the others are values in the uniforms
    std::array<uint8_t, 16> formats{};               // 0: the host fetches it as floats. Else the low byte of 0x1740 (type, count << 4): the input is the console's own bytes as whole words (R32_UINT to
                                                     // R32G32B32A32_UINT), and the code turns them round and decodes them
    uint32_t first = 0;                              // the slot of program[0]
    std::array<uint8_t, 4> textures{};               // TextureClass of the vertex units: the dimension and kTextureTexels
    bool clip_in_fragments = false;                  // for hosts whose vertex shaders have no clip distances: they go to the fragment program, whose key then has clip_planes
    auto operator<=>(const VertexKey&) const = default;
};
struct FragmentKey {
    std::vector<uint32_t> program;                   // the words with constants masked out
    uint32_t control = 0;                            // 0x1D60
    std::array<uint8_t, 16> textures{};              // TextureClass: dimension, depth comparison, unnormalised, remap class
    // alpha_test: 0, or the function (0x308: 0x200-0x207), with kAlphaBytes when the target holds alpha in 8 bits. fog: 0x8CC. point_sprites: 0x1EE8 while points are drawn, else 0.
    // clip_planes: a bit for each plane that this program checks itself. two_sided: 0x142C. targets: a bit for each colour that goes out: r0 or h0, r2 or h4, r3 or h6, r4 or h8.
    uint32_t alpha_test = 0, fog = 0, point_sprites = 0, clip_planes = 0, two_sided = 0, targets = 1;
    bool srgb = false;                               // the colours are encoded before they are written
    bool flat = false;                               // colours of the provoking vertex (0x368)
    uint16_t plane_coordinates = 0, centroid = 0;    // coordinates 0-9 with bit 0 and with bit 4 of 0xB40: only x and y come from the vertices; taken at the covered part of the pixel
    auto operator<=>(const FragmentKey&) const = default;
};
inline constexpr uint32_t kAlphaBytes = 0x1000;

// ---- finding programs
struct FragmentSource { uint32_t bytes = 0; std::vector<uint32_t> constant_offsets; };       // where in the program its constants lie: 16 bytes each
// `memory` may go on behind the program. False: there is no end in it. `masked`: the words as the instructions are numbered (halves in their places), constants zero.
bool scan_fragment_program(std::span<const uint8_t> memory, FragmentSource& source, std::vector<uint32_t>& masked);
// Follows the program from `start` and sets program, first and start. False: it leaves the 512 slots or has no end.
bool scan_vertex_program(std::span<const std::array<uint32_t, 4>> memory, uint32_t start, VertexKey& key);

// ---- translation
struct Translated { d3d11x::TranslatedShader shader; std::string error; };
Translated translate_vertex(const VertexKey& key);
Translated translate_fragment(const FragmentKey& key, const FragmentSource& source);
std::string disassemble_vertex(std::span<const std::array<uint32_t, 4>> program);
std::string disassemble_fragment(std::span<const uint8_t> memory);

// ---- between the stages: every vertex shader writes all of these, vec4 each, (0, 0, 0, 1) where the program does not or 0x1FF4 leaves it out
enum VaryingLocation : uint32_t {
    kVaryingFrontColor = 0, kVaryingBackColor = 2,   // two each: diffuse, specular
    kVaryingFog = 4,                                 // x; y, z, w: the clip distances of planes 0-2 with clip_in_fragments
    kVaryingCoordinate = 5,                          // ten
    kVaryingClip = 15,                               // x, y, z: planes 3-5, only with clip_in_fragments
};

// ---- the uniform buffer of each stage: slot 0, laid out as std140 has it
struct VertexUniforms {
    float constants[468][4] = {};
    float attributes[16][4] = {};                    // of the attributes that are not arrays
    float position_scale[4] = {1, 1, 1, 1}, position_offset[4] = {};                          // host position = position * scale + position.w * offset; the fourth ones stay 1 and 0
    float clip_scale[8] = {}, clip_offset[8] = {1, 1, 1, 1, 1, 1, 1, 1};                      // plane n (six): distance = the program's * scale + offset; 0 and 1 for a plane that is off
    float texture_scale[4][4] = {{1, 1, 1, 0}, {1, 1, 1, 0}, {1, 1, 1, 0}, {1, 1, 1, 0}};   // of a vertex unit with kTextureTexels: one over the size
    float point_size = 1;                            // when the program writes none
    uint32_t branch_bits = 0;                        // 0x1FF8
    uint32_t unused[2] = {};
};
static_assert(sizeof(VertexUniforms) == 7920);
struct FragmentUniforms {
    float window[4] = {1, 1, 0, 0};                  // WPOS = pixel * (x, y) + (z, w)
    float fog[2] = {};                               // 0x8D0, 0x8D4
    float alpha_reference = 0, unused = 0;
    struct Unit { float scale[3] = {1, 1, 1}; uint32_t control = 0xAAE4; } units[16];        // control: bits 0-16 the remap word, 20-23 gamma and 24-27 2x - 1 of r, g, b, a
};
static_assert(sizeof(FragmentUniforms) == 288);      // the constants follow, 16 bytes each, in the order of constant_offsets

// ---- from the registers
void read_key(const State& state, VertexKey& key);                       // the program, output_mask, inputs; formats, textures and clip_in_fragments stay
bool read_key(const State& state, bool points, FragmentKey& key);        // all but program, textures and clip_planes; false: a value that is not known, with a line in the log
void read_uniforms(const State& state, uint32_t width, uint32_t height, VertexUniforms& uniforms);           // width, height: of the render target. attributes stay
void read_uniforms(const State& state, FragmentUniforms& uniforms);      // window and units stay
void read_fragment_constants(std::span<const uint8_t> memory, const FragmentSource& source, std::span<std::byte> to);         // as floats of this machine

}  // namespace nue::legacy::ps3::rsx
