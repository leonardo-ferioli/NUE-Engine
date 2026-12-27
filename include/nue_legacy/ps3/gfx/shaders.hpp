// The RSX's own programs -> SPIR-V. A vertex program is 128-bit words sent through the FIFO; a fragment program lies in the RSX's memory with its constants between
// the instructions, where the game changes them: they are found here and become uniforms.
#pragma once
#include "nue_legacy/d3d11x/spirv.hpp"
#include "nue_legacy/ps3/gfx/rsx.hpp"

#include <array>
#include <compare>
#include <span>
#include <string>
#include <vector>

namespace nue::legacy::ps3::rsx {

struct VertexKey {                                   // what is built into the code besides the program
    std::vector<std::array<uint32_t, 4>> program;    // from its start to the instruction with the end bit, reachable parts
    uint32_t start = 0, output_mask = 0, inputs = 0; // attributes 0-15 that are arrays; the others are constant values in the uniforms
    std::array<uint8_t, 16> formats{};               // component type and count, for those the host cannot fetch
    auto operator<=>(const VertexKey&) const = default;
};
struct FragmentKey {
    std::vector<uint32_t> program;                   // the words with constants masked out
    uint32_t control = 0;                            // 0x1D60
    std::array<uint8_t, 16> textures{};              // dimension, depth comparison, unnormalised, remap class
    uint32_t alpha_test = 0, fog = 0, point_sprites = 0, clip_planes = 0, two_sided = 0, targets = 1;
    bool srgb = false;
    auto operator<=>(const FragmentKey&) const = default;
};
struct FragmentSource { uint32_t bytes = 0; std::vector<uint32_t> constant_offsets; };       // where in the program its constants lie: 16 bytes each
bool scan_fragment_program(std::span<const uint8_t> memory, FragmentSource& source, std::vector<uint32_t>& masked);

struct Translated { d3d11x::TranslatedShader shader; std::string error; };
Translated translate_vertex(const VertexKey& key);
Translated translate_fragment(const FragmentKey& key, const FragmentSource& source);
std::string disassemble_vertex(std::span<const std::array<uint32_t, 4>> program);
std::string disassemble_fragment(std::span<const uint8_t> memory);

}  // namespace nue::legacy::ps3::rsx
