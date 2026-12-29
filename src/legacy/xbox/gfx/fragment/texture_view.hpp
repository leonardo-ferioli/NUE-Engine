// What a fragment shader expects of the texture that a stage reads. The part that makes the textures (texture/) delivers them so, and both sides ask these functions.
//
//   Channels are the chip's own: r, g, b, a as a combiner would see them without signs, 0 to 1. A channel that the format does not have is what the chip gives (alpha 1).
//   Sizes are those of the memory: a texture with border texels is delivered whole, with everything that lies around it, and the shader moves the coordinates.
//   Addresses (wrap, mirror, clamp, border) and filters are the sampler's, except where README.md says that the shader does them.
#pragma once
#include "kelvin/state.hpp"

#include <array>

namespace nue::legacy::xbox::gfx::frag {

enum class Shape : uint8_t { Flat, Volume, Cube };                  // a texture of one dimension is a flat one

enum class Texels : uint8_t {
    Color,                                                          // four channels
    Y16,                                                            // the 16-bit number in r (R16_UNORM)
    YB16YA16,                                                       // the low half of the word in r, the high half in g (R16G16_UNORM)
    DepthFixed, DepthFloat,                                         // the depth in r, as a part of depth_maximum(): what a depth target of the renderer holds
};

struct TextureView {
    Shape shape = Shape::Flat;
    Texels texels = Texels::Color;
    // Channels (bit 0 red to bit 3 alpha) whose byte is delivered with its highest bit inverted: 80 as 00, 00 as 80, 7F as FF. Those are the channels that the state calls
    // signed, and so a filter goes from -1 to 0 as the console's does, where the plain bytes would go from FF down to 00. The byte of a channel that the format does not
    // have is FF, and is inverted like the others. Never for compressed formats: their bytes stay as they are.
    uint8_t inverted = 0;
};
TextureView texture_view(const KelvinState& state, unsigned stage);
uint32_t signed_channels(const KelvinState& state, unsigned stage);                             // bit 0 red to bit 3 alpha

// Of level 0, in texels, as it lies in memory.
std::array<uint32_t, 3> stored_size(const KelvinState& state, unsigned stage);
bool has_border(const KelvinState& state, unsigned stage);          // four texels around it that are part of the texture
std::array<uint32_t, 3> logical_size(const KelvinState& state, unsigned stage);                 // without the border

// Of a colour format's number (kTextureFormat, bits 8 to 15).
bool is_linear(uint32_t format);                                    // rows one after the other: its coordinates are texels
bool has_alpha(uint32_t format);
bool is_compressed(uint32_t format);
float depth_maximum(uint32_t format);                               // the depth that 1.0 stands for; 0 for a format that is not a depth

constexpr float kDepthMaximum16 = 65535.0f, kDepthMaximum24 = 16777215.0f, kDepthMaximumFloat16 = 511.9375f;
// A 24-bit float reaches 3.4e38, whose inverse is no normal number. Direct3D 8 on the console puts its far plane at 1e30.
constexpr float kDepthMaximumFloat24 = 1e30f;

constexpr uint32_t texture_format(uint32_t format_word) { return format_word >> 8 & 0xFF; }

}  // namespace nue::legacy::xbox::gfx::frag
