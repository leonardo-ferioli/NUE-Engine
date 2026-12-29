#include "fragment/texture_view.hpp"

#include <algorithm>

namespace nue::legacy::xbox::gfx::frag {

bool is_compressed(uint32_t format) { return format == 0x0C || format == 0x0E || format == 0x0F; }

bool is_linear(uint32_t format) {
    switch (format) {
        case 0x10: case 0x11: case 0x12: case 0x13: case 0x16: case 0x17:                       // 1555, 565, 8888, Y8, R8B8, G8B8
        case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20:                       // AY8, X1555, 4444, X888, A8, A8Y8
        case 0x24: case 0x25: case 0x34:                                                        // the two orders of YUV, and the one with alpha
        case 0x2E: case 0x2F: case 0x30: case 0x31:                                             // depth
        case 0x35: case 0x36: case 0x37:                                                        // Y16, YB16YA16, R6G5B5
        case 0x3F: case 0x40: case 0x41: return true;                                           // ABGR, BGRA, RGBA
        default: return false;
    }
}

bool has_alpha(uint32_t format) {
    switch (format) {
        case 0x00: case 0x13:                                                                   // Y8
        case 0x03: case 0x1C: case 0x05: case 0x11: case 0x07: case 0x1E:                       // X1555, 565, X888
        case 0x16: case 0x17: case 0x24: case 0x25: case 0x27: case 0x28: case 0x29: case 0x37: // two bytes, YUV, R6G5B5
        case 0x2A: case 0x2B: case 0x2C: case 0x2D: case 0x2E: case 0x2F: case 0x30: case 0x31: // depth
        case 0x32: case 0x35: return false;                                                     // Y16
        default: return true;
    }
}

float depth_maximum(uint32_t format) {
    switch (format) {
        case 0x2A: case 0x2E: return kDepthMaximum24;
        case 0x2B: case 0x2F: return kDepthMaximumFloat24;
        case 0x2C: case 0x30: return kDepthMaximum16;
        case 0x2D: case 0x31: return kDepthMaximumFloat16;
        default: return 0;
    }
}

TextureView texture_view(const KelvinState& s, unsigned stage) {
    TextureView v;
    const uint32_t word = s.texture(stage, kTextureFormat), format = texture_format(word);
    v.shape = word & 4 ? Shape::Cube : (word >> 4 & 15) == 3 ? Shape::Volume : Shape::Flat;
    if (depth_maximum(format) > 0) v.texels = format & 1 ? Texels::DepthFloat : Texels::DepthFixed;
    else if (format == 0x32 || format == 0x35) v.texels = Texels::Y16;
    else if (format == 0x33 || format == 0x36) v.texels = Texels::YB16YA16;
    if (v.texels == Texels::Color && !is_compressed(format)) v.inverted = uint8_t(signed_channels(s, stage));
    return v;
}

uint32_t signed_channels(const KelvinState& s, unsigned stage) {
    const uint32_t flags = s.texture(stage, kTextureFilter) >> 28;                              // alpha, red, green, blue
    return flags >> 1 | (flags & 1) << 3;
}

std::array<uint32_t, 3> logical_size(const KelvinState& s, unsigned stage) {
    const uint32_t word = s.texture(stage, kTextureFormat);
    if (is_linear(texture_format(word))) {
        const uint32_t rectangle = s.texture(stage, kTextureImageRect);
        return {std::max(rectangle >> 16, 1u), std::max(rectangle & 0xFFFF, 1u), 1};
    }
    return {1u << (word >> 20 & 15), 1u << (word >> 24 & 15), 1u << (word >> 28 & 15)};
}

bool has_border(const KelvinState& s, unsigned stage) {
    const uint32_t word = s.texture(stage, kTextureFormat);
    return !(word & 8) && !is_linear(texture_format(word));
}

// With a border, every axis that the texture has takes twice its size, and at least 16 texels: four before it, the rest behind.
std::array<uint32_t, 3> stored_size(const KelvinState& s, unsigned stage) {
    std::array<uint32_t, 3> size = logical_size(s, stage);
    if (!has_border(s, stage)) return size;
    const uint32_t axes = std::clamp(s.texture(stage, kTextureFormat) >> 4 & 15, 1u, 3u);
    for (uint32_t n = 0; n < axes; ++n) size[n] = std::max(2 * size[n], 16u);
    return size;
}

}  // namespace nue::legacy::xbox::gfx::frag
