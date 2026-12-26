// Textures of the RSX: formats, the swizzled (Morton) and linear layouts, mip chains, the remap word. Texel data is big-endian.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"
#include "nue_legacy/ps3/gfx/rsx.hpp"

#include <span>
#include <vector>

namespace nue::legacy::ps3::rsx {

struct TextureView {                                 // one unit's registers, read
    Location location = Location::Local;
    uint32_t offset = 0, format = 0 /* without 0x20 and 0x40 */, width = 0, height = 0, depth = 1, mips = 1, pitch = 0, dimension = 2, remap = 0xAAE4;
    bool swizzled = false, normalized = true, cube = false, enabled = false;
    uint32_t address = 0, filter = 0, control0 = 0, border = 0;
};
TextureView read_texture(const State& state, uint32_t unit);
TextureView read_vertex_texture(const State& state, uint32_t unit);
uint32_t texture_bytes(const TextureView& t);        // what it takes in memory, all levels and faces
struct Decoded { d3d11x::ResourceDesc desc; std::vector<std::byte> bytes; };      // laid out as subresource_layout() says, native byte order, BC blocks as they are
bool decode_texture(const TextureView& t, std::span<const uint8_t> memory, Decoded& out);
d3d11x::SamplerDesc read_sampler(const TextureView& t);

struct SurfaceView { Location location[5]; uint32_t offset[5] = {}, pitch[5] = {}; uint32_t width = 0, height = 0, color_format = 0, depth_format = 0, targets = 0, samples = 0; bool swizzled = false; };     // four colours, depth
SurfaceView read_surface(const State& state);
d3d11x::Format host_color(uint32_t format);
// Between a target's plain rows and memory in its format, for read-backs and for targets the game filled itself.
bool surface_to_memory(uint32_t color_format, std::span<const std::byte> rows, uint32_t row_pitch, uint32_t width, uint32_t height, std::span<uint8_t> memory, uint32_t pitch);
bool surface_from_memory(uint32_t color_format, std::span<const uint8_t> memory, uint32_t pitch, uint32_t width, uint32_t height, std::span<std::byte> rows, uint32_t row_pitch);

}  // namespace nue::legacy::ps3::rsx
