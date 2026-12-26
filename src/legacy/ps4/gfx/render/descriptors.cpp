// Descriptors (nue_legacy/ps4/gfx/descriptors.hpp). Bit positions from AMD's public register headers (SQ_BUF_RSRC_WORD0-3, SQ_TEX_RSRC_WORD0-7, SQ_TEX_SAMPLER_WORD0-3).
#include "nue_legacy/ps4/gfx/descriptors.hpp"

namespace nue::legacy::ps4::gpu {
namespace {
uint32_t bits(uint32_t word, unsigned low, unsigned count) { return word >> low & ((1u << count) - 1); }
using nue::d3d11x::Format;
}  // namespace

BufferDescriptor read_buffer(const uint32_t w[4]) {
    BufferDescriptor d;
    d.address = uint64_t(bits(w[1], 0, 8)) << 32 | w[0];
    d.stride = bits(w[1], 16, 14);
    d.swizzled = bits(w[1], 31, 1);
    d.records = w[2];
    for (unsigned i = 0; i < 4; ++i) d.swizzle[i] = Swizzle(bits(w[3], 3 * i, 3));
    d.number_format = uint8_t(bits(w[3], 12, 3));
    d.data_format = uint8_t(bits(w[3], 15, 4));
    d.element_size = uint8_t(bits(w[3], 19, 2));
    d.index_stride = uint8_t(bits(w[3], 21, 2));
    d.add_thread_id = bits(w[3], 23, 1);
    return d;
}

TextureDescriptor read_texture(const uint32_t w[8]) {
    TextureDescriptor d;
    d.address = (uint64_t(bits(w[1], 0, 6)) << 32 | w[0]) << 8;
    d.address &= (1ull << 40) - 1;
    d.min_lod = float(bits(w[1], 8, 12)) / 256.0f;
    d.data_format = uint8_t(bits(w[1], 20, 6));
    d.number_format = uint8_t(bits(w[1], 26, 4));
    d.width = bits(w[2], 0, 14) + 1;
    d.height = bits(w[2], 14, 14) + 1;
    for (unsigned i = 0; i < 4; ++i) d.swizzle[i] = Swizzle(bits(w[3], 3 * i, 3));
    d.base_level = bits(w[3], 12, 4);
    d.last_level = bits(w[3], 16, 4);
    d.tile_mode = uint8_t(bits(w[3], 20, 5));
    d.pow2_padded = bits(w[3], 25, 1);
    d.type = TextureType(bits(w[3], 28, 4));
    d.depth = bits(w[4], 0, 13) + 1;
    d.pitch = bits(w[4], 13, 14) + 1;
    d.base_layer = bits(w[5], 0, 13);
    d.last_layer = bits(w[5], 13, 13);
    return d;
}

nue::d3d11x::SamplerDesc read_sampler(const uint32_t w[4], uint32_t& border_index) {
    // clamp modes: 0 wrap, 1 mirror, 2 clamp to the last texel, 3 mirror once, 4 half border, 5 mirror once half border, 6 border, 7 mirror once border
    static constexpr uint32_t kAddress[8] = {1, 2, 3, 5, 4, 5, 4, 5};
    static constexpr nue::d3d11x::Comparison kCompare[8] = {nue::d3d11x::Comparison::Never, nue::d3d11x::Comparison::Less, nue::d3d11x::Comparison::Equal, nue::d3d11x::Comparison::LessEqual,
                                                            nue::d3d11x::Comparison::Greater, nue::d3d11x::Comparison::NotEqual, nue::d3d11x::Comparison::GreaterEqual, nue::d3d11x::Comparison::Always};
    nue::d3d11x::SamplerDesc d;
    d.address_u = kAddress[bits(w[0], 0, 3)];
    d.address_v = kAddress[bits(w[0], 3, 3)];
    d.address_w = kAddress[bits(w[0], 6, 3)];
    const uint32_t ratio = bits(w[0], 9, 3);
    d.max_anisotropy = 1u << (ratio > 4 ? 4 : ratio);
    d.comparison = kCompare[bits(w[0], 12, 3)];
    d.min_lod = float(bits(w[1], 0, 12)) / 256.0f;
    d.max_lod = float(bits(w[1], 12, 12)) / 256.0f;
    const int32_t bias = int32_t(bits(w[2], 0, 14) << 18) >> 18;                                      // signed, 8 bits of fraction
    d.mip_bias = float(bias) / 256.0f;
    const uint32_t mag = bits(w[2], 20, 2), min = bits(w[2], 22, 2), mip = bits(w[2], 26, 2);         // 0 point, 1 linear, 2 and 3 the same with anisotropy; mip: 0 none, 1 point, 2 linear
    const bool compare = d.comparison != nue::d3d11x::Comparison::Never;
    d.filter = (mag | min) & 2 ? 0x55u : (min & 1 ? 0x10u : 0) | (mag & 1 ? 0x4u : 0) | (mip == 2 ? 0x1u : 0);                 // D3D11_FILTER
    if (compare) d.filter |= 0x80;
    if (mip == 0) d.max_lod = d.min_lod;
    const uint32_t border = bits(w[3], 30, 2);                                                        // transparent black, opaque black, white, the title's table
    border_index = border == 3 ? bits(w[3], 0, 12) : ~0u;
    if (border == 1) d.border = {0, 0, 0, 1};
    if (border == 2) d.border = {1, 1, 1, 1};
    return d;
}

nue::d3d11x::Format format_of(uint8_t data, uint8_t number) {
    // DXGI numbers by the meaning of the bits: [unorm, snorm, uint, sint, float, srgb]; 0: there is none
    struct Row { uint8_t data; uint16_t unorm, snorm, uint, sint, real, srgb; };
    static constexpr Row kRows[] = {
        {1, 61, 63, 62, 64, 0, 0},       {2, 56, 58, 57, 59, 54, 0},     {3, 49, 51, 50, 52, 0, 0},       {4, 0, 0, 42, 43, 41, 0},        {5, 35, 37, 36, 38, 34, 0},     {6, 0, 0, 0, 0, 26, 0},
        {9, 24, 0, 25, 0, 0, 0},        {10, 28, 31, 30, 32, 0, 29},     {11, 0, 0, 17, 18, 16, 0},       {12, 11, 13, 12, 14, 10, 0},    {13, 0, 0, 7, 8, 6, 0},
        {14, 0, 0, 3, 4, 2, 0},          {16, 85, 0, 0, 0, 0, 0},        {17, 86, 0, 0, 0, 0, 0},         {19, 115, 0, 0, 0, 0, 0},        {34, 0, 0, 0, 0, 67, 0},
        {35, 71, 0, 0, 0, 0, 72},        {36, 74, 0, 0, 0, 0, 75},       {37, 77, 0, 0, 0, 0, 78},        {38, 80, 81, 0, 0, 0, 0},        {39, 83, 84, 0, 0, 0, 0},       {40, 95, 96, 0, 0, 95, 0},
        {41, 98, 0, 0, 0, 0, 99},
    };
    for (const Row& r : kRows) {
        if (r.data != data) continue;
        switch (NumberFormat(number)) {
        case NumberFormat::Unorm: case NumberFormat::Uscaled: return Format(r.unorm);
        case NumberFormat::Snorm: case NumberFormat::Sscaled: case NumberFormat::SnormNegativeZero: return Format(r.snorm);
        case NumberFormat::Uint: return Format(r.uint);
        case NumberFormat::Sint: return Format(r.sint);
        case NumberFormat::Float: return Format(r.real);
        case NumberFormat::Srgb: return Format(r.srgb);
        }
    }
    return Format::Unknown;
}

}  // namespace nue::legacy::ps4::gpu
