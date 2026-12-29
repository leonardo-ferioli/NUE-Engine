#include "formats.hpp"

#include <bx/math.h>

#include <cstring>

namespace nue::legacy::raster::gpu {

namespace {

using Host = bgfx::TextureFormat;

constexpr const char* kNames[] = {"rgba8", "rgb5a1", "r8", "r16", "rgba16f", "depth"};

uint16_t load16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
void store16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }

uint8_t five_to_eight(uint32_t v) { return uint8_t(((v & 31) * 255 + 15) / 31); }
uint16_t eight_to_five(uint32_t v) { return uint16_t((v * 31 + 127) / 255); }

}  // namespace

void Formats::choose(const bgfx::Caps& caps, std::string& remarks) {
    static constexpr Host::Enum choices[][2] = {
        {Host::RGBA8, Host::RGBA8}, {Host::BGR5A1, Host::RGBA8}, {Host::R8, Host::R8}, {Host::R16, Host::R32F}, {Host::RGBA16F, Host::RGBA32F}, {Host::D24S8, Host::D32FS8},
    };
    for (unsigned f = 0; f < unsigned(Format::count); ++f) {
        auto can = [&](Host::Enum h, uint32_t what) { return (caps.formats[h] & what) == what; };
        // Of a depth buffer bgfx says only whether it can be drawn to; all of them can be read then.
        const uint32_t both = BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER | (Format(f) == Format::depth ? 0u : uint32_t(BGFX_CAPS_FORMAT_TEXTURE_2D));
        // OpenGL ES keeps the 16 bits of this one in another order, and calls it the same.
        const bool other_order = Format(f) == Format::rgb5a1 && caps.rendererType == bgfx::RendererType::OpenGLES;
        const Host::Enum first = other_order ? choices[f][1] : choices[f][0], second = choices[f][1];
        chosen_[f] = can(first, both) ? first : can(second, both) ? second : first;
        drawable_[f] = can(chosen_[f], both);
        spare_[f] = chosen_[f] != second && can(second, both) ? second : Host::Unknown;
        if (chosen_[f] != choices[f][0]) remarks += std::string(kNames[f]) + " is kept with more bits: the renderer has no texture of that format that it can draw to\n";
        if (!drawable_[f]) remarks += std::string(kNames[f]) + " cannot be drawn to\n";
    }
}

bool Formats::widen(Format f) {
    Host::Enum& spare = spare_[unsigned(f)];
    if (spare == Host::Unknown) return false;
    chosen_[unsigned(f)] = spare;
    spare = Host::Unknown;
    return true;
}

uint32_t Formats::host_bytes(Host::Enum f) {
    switch (f) {
        case Host::R8: return 1;
        case Host::BGR5A1: case Host::R16: return 2;
        case Host::RGBA16F: return 8;
        case Host::RGBA32F: return 16;
        default: return 4;
    }
}

void Formats::to_host(Format f, const uint8_t* from, uint8_t* to, uint32_t width) const {
    const Host::Enum host = of(f);
    if (f == Format::rgb5a1 && host == Host::BGR5A1) {
        for (uint32_t n = 0; n < width; ++n) store16(to + n * 2, swap_red_and_blue(load16(from + n * 2)));
    } else if (f == Format::rgb5a1) {
        for (uint32_t n = 0; n < width; ++n, to += 4) {
            const uint32_t v = load16(from + n * 2);
            to[0] = five_to_eight(v);
            to[1] = five_to_eight(v >> 5);
            to[2] = five_to_eight(v >> 10);
            to[3] = v & 0x8000 ? 255 : 0;
        }
    } else if (f == Format::r16 && host == Host::R32F) {
        for (uint32_t n = 0; n < width; ++n) {
            const float v = float(load16(from + n * 2)) / 65535.0f;
            std::memcpy(to + n * 4, &v, 4);
        }
    } else if (f == Format::rgba16f && host == Host::RGBA32F) {
        for (uint32_t n = 0; n < width * 4; ++n) {
            const float v = bx::halfToFloat(load16(from + n * 2));
            std::memcpy(to + n * 4, &v, 4);
        }
    } else {
        std::memcpy(to, from, size_t(width) * bytes_per_pixel(f));
    }
}

void Formats::from_host(Format f, const uint8_t* from, uint8_t* to, uint32_t width) const {
    const Host::Enum host = of(f);
    if (f == Format::rgb5a1 && host == Host::BGR5A1) {
        for (uint32_t n = 0; n < width; ++n) store16(to + n * 2, swap_red_and_blue(load16(from + n * 2)));
    } else if (f == Format::rgb5a1) {
        for (uint32_t n = 0; n < width; ++n, from += 4) store16(to + n * 2, uint16_t(eight_to_five(from[0]) | eight_to_five(from[1]) << 5 | eight_to_five(from[2]) << 10 | (from[3] >= 128 ? 0x8000 : 0)));
    } else if (f == Format::r16 && host == Host::R32F) {
        for (uint32_t n = 0; n < width; ++n) {
            float v;
            std::memcpy(&v, from + n * 4, 4);
            store16(to + n * 2, uint16_t(!(v > 0) ? 0 : v >= 1 ? 65535 : uint32_t(v * 65535.0f + 0.5f)));
        }
    } else if (f == Format::rgba16f && host == Host::RGBA32F) {
        for (uint32_t n = 0; n < width * 4; ++n) {
            float v;
            std::memcpy(&v, from + n * 4, 4);
            store16(to + n * 2, bx::halfFromFloat(v));
        }
    } else {
        std::memcpy(to, from, size_t(width) * bytes_per_pixel(f));
    }
}

}  // namespace nue::legacy::raster::gpu
