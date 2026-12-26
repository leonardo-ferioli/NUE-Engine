// Resource descriptors as shaders find them in their user data or in tables: buffer (V#, 4 words), texture (T#, 8 words), sampler (S#, 4 words). Plain decoding of AMD's
// public SQ_BUF_RSRC, SQ_TEX_RSRC and SQ_TEX_SAMPLER words; turning them into resources is render/'s.
#pragma once
#include "nue_legacy/d3d11x/types.hpp"

#include <cstdint>

namespace nue::legacy::ps4::gpu {

enum class TextureType : uint8_t { Buffer = 0, Color1D = 8, Color2D = 9, Color3D = 10, Cube = 11, Color1DArray = 12, Color2DArray = 13, Color2DMsaa = 14, Color2DMsaaArray = 15 };
enum class NumberFormat : uint8_t { Unorm = 0, Snorm = 1, Uscaled = 2, Sscaled = 3, Uint = 4, Sint = 5, SnormNegativeZero = 6, Float = 7, Srgb = 9 };
enum class Swizzle : uint8_t { Zero = 0, One = 1, X = 4, Y = 5, Z = 6, W = 7 };

struct BufferDescriptor {
    uint64_t address = 0;                                // 40 bits
    uint32_t stride = 0, records = 0;
    Swizzle swizzle[4] = {};
    uint8_t number_format = 0, data_format = 0;
    uint8_t element_size = 0, index_stride = 0;
    bool swizzled = false, add_thread_id = false;
    uint64_t bytes() const { return stride ? uint64_t(stride) * records : records; }
    explicit operator bool() const { return address != 0; }
};
struct TextureDescriptor {
    uint64_t address = 0;                                // 40 bits, in units of 256 bytes
    TextureType type = TextureType::Color2D;
    uint32_t width = 1, height = 1, depth = 1, pitch = 1;                    // in texels
    uint32_t base_level = 0, last_level = 0, base_layer = 0, last_layer = 0; // of multisampled textures last_level is log2 of the samples
    float min_lod = 0;
    uint8_t data_format = 0, number_format = 0, tile_mode = 0;
    Swizzle swizzle[4] = {};
    bool pow2_padded = false;
    explicit operator bool() const { return address != 0; }
};
BufferDescriptor read_buffer(const uint32_t words[4]);
TextureDescriptor read_texture(const uint32_t words[8]);
nue::d3d11x::SamplerDesc read_sampler(const uint32_t words[4], uint32_t& border_index);      // border_index: ~0, or the entry of the title's table of border colours

// The renderer's format of a texel; Unknown: none has these bits. `srgb` textures and depth formats that are read as colour included.
nue::d3d11x::Format format_of(uint8_t data_format, uint8_t number_format);

}  // namespace nue::legacy::ps4::gpu
