// Shader programs of the Switch's GPU (Maxwell machine code, as titles ship them) to SPIR-V for NUE's renderer. No guest, no NVN: bytes in, a TranslatedShader of
// nue_legacy/d3d11x/gpu.hpp out.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"

#include <span>
#include <string>

namespace nue::legacy::nx::maxwell {

enum class Stage : uint32_t { Vertex = 1, TessellationControl, TessellationEvaluation, Geometry, Pixel, Compute };       // 1 to 5 as in the program's header

// How the numbers of a translated shader's bindings are to be read (ShaderBinding::slot):
//   constant buffer s   0 to 13: the title's uniform block s, c[3 + s]. 14: the driver's block (DriverConstants), what of c[0] is not a table
//   structured or raw buffer, read or written   s: storage buffer s of the stage
//   texture s, sampler s   combined texture slot s (0 to 31); separate ones from 32 (textures) and 0 (samplers) on, as `combined` says
//   storage texture s   image slot s
struct TextureUse { uint32_t slot = 0; bool combined = true, shadow = false; uint32_t dimension = 2; bool array = false, cube = false; };      // the instruction says it, not the texture

struct Options {
    bool depth_minus_one_to_one = true;         // the device's depth mode: the last stage before the rasterizer turns it into 0 to 1
    bool flip_y = true;                         // the window's origin is below
    uint32_t alpha_test = 7;                    // comparison, 0 never to 7 always; becomes a discard in the pixel shader. The reference is in the driver's block
    uint32_t point_size_from_state = 0;         // 1: the vertex shader writes the driver block's value
    std::span<const uint32_t> constants;        // c[1]: literals that the title's compiler put beside the code. They are folded in
    uint32_t local_size[3] = {1, 1, 1};         // compute
    uint32_t shared_bytes = 0;
    uint32_t attribute_types[32] = {};          // vertex: 0 float, 1 int, 2 uint, by generic input
    bool names = false;
};
// The layout of the driver's block, which the graphics module fills for each draw.
struct DriverConstants { float alpha_reference = 0, point_size = 1; uint32_t base_vertex = 0, base_instance = 0, dispatch[3] = {}, draw = 0; };

struct Info {                                   // what the graphics module has to know beside the bindings
    Stage stage = Stage::Vertex;
    std::vector<TextureUse> textures, images;
    uint32_t local_memory = 0;
    std::string notes;                          // what was approximated
};
struct Outcome { bool ok = false; std::string error; };                                     // error: "BRX at 0x1c8: the table was not found"

// `code`: what NVNshaderData::data points to: 0x30 bytes of NVN's, the program header, the instructions; it may be longer than the program. Of compute, no program header.
Outcome translate(std::span<const std::byte> code, Stage stage, const Options& options, d3d11x::TranslatedShader& out, Info& info);
std::string disassemble(std::span<const std::byte> code, Stage stage);

}  // namespace nue::legacy::nx::maxwell
