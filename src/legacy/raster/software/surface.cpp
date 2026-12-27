#include "surface.hpp"

#include <algorithm>
#include <cstring>

#pragma STDC FP_CONTRACT OFF

namespace nue::legacy::raster::software {

Surface::Surface(const TextureDesc& description) : desc(description) {
    size_t size = 0;
    for (uint32_t n = 0; n < desc.levels; ++n) {
        const Level level{std::max(1u, desc.width >> n), std::max(1u, desc.height >> n), size};
        levels.push_back(level);
        size += size_t(level.width) * level.height * pixel_bytes();
    }
    bytes.assign(size, kUnwritten);
}

Four Surface::load(uint32_t level, uint32_t x, uint32_t y) const {
    const uint8_t* p = at(level, x, y);
    uint16_t v[4];
    switch (desc.format) {
        case Format::rgba8: return {float(p[0]) / 255.0f, float(p[1]) / 255.0f, float(p[2]) / 255.0f, float(p[3]) / 255.0f};
        case Format::rgb5a1:
            std::memcpy(v, p, 2);
            return {float(v[0] & 31) / 31.0f, float(v[0] >> 5 & 31) / 31.0f, float(v[0] >> 10 & 31) / 31.0f, float(v[0] >> 15)};
        case Format::r8: return {float(p[0]) / 255.0f, 0, 0, 1};
        case Format::r16:
            std::memcpy(v, p, 2);
            return {float(v[0]) / 65535.0f, 0, 0, 1};
        case Format::rgba16f:
            std::memcpy(v, p, 8);
            return {from_half(v[0]), from_half(v[1]), from_half(v[2]), from_half(v[3])};
        default: return {0, 0, 0, 0};
    }
}

void Surface::store(uint32_t x, uint32_t y, const Four& color, uint8_t channels) {
    uint8_t* p = at(0, x, y);
    switch (desc.format) {
        case Format::rgba8:
            for (unsigned c = 0; c < 4; ++c) if (channels >> c & 1) p[c] = uint8_t(to_steps(color[c], 255));
            break;
        case Format::rgb5a1: {
            uint16_t v;
            std::memcpy(&v, p, 2);
            for (unsigned c = 0; c < 4; ++c) {
                if (!(channels >> c & 1)) continue;
                const uint32_t top = c == 3 ? 1 : 31;
                v = uint16_t((v & ~(top << (5 * c))) | to_steps(color[c], top) << (5 * c));
            }
            std::memcpy(p, &v, 2);
            break;
        }
        case Format::r8:
            if (channels & 1) p[0] = uint8_t(to_steps(color[0], 255));
            break;
        case Format::r16:
            if (channels & 1) {
                const uint16_t v = uint16_t(to_steps(color[0], 65535));
                std::memcpy(p, &v, 2);
            }
            break;
        case Format::rgba16f:
            for (unsigned c = 0; c < 4; ++c) {
                if (!(channels >> c & 1)) continue;
                const uint16_t v = to_half(color[c]);
                std::memcpy(p + 2 * c, &v, 2);
            }
            break;
        default: break;
    }
}

uint32_t Surface::depth_word(uint32_t x, uint32_t y) const {
    uint32_t word;
    std::memcpy(&word, at(0, x, y), 4);
    return word;
}
void Surface::set_depth_word(uint32_t x, uint32_t y, uint32_t word) { std::memcpy(at(0, x, y), &word, 4); }

uint32_t full_chain(uint32_t width, uint32_t height) {
    uint32_t count = 1;
    for (uint32_t size = std::max(width, height); size > 1; size >>= 1) ++count;
    return count;
}

}  // namespace nue::legacy::raster::software
