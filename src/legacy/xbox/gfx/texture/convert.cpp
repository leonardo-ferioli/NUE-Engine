#include "texture/convert.hpp"

#include <cstring>

namespace nue::legacy::xbox::gfx::tex {
namespace {

constexpr uint32_t kOpaque = 0xFF000000;

constexpr uint32_t pack(uint32_t a, uint32_t r, uint32_t g, uint32_t b) { return a << 24 | r << 16 | g << 8 | b; }
constexpr uint32_t four(uint32_t v) { return (v & 15) * 17; }
constexpr uint32_t five(uint32_t v) { return (v & 31) << 3 | (v & 31) >> 2; }
constexpr uint32_t six(uint32_t v) { return (v & 63) << 2 | (v & 63) >> 4; }
constexpr uint32_t one(uint32_t v) { return v & 1 ? 255 : 0; }

// One word of type T per texel, and the A8R8G8B8 word that `argb` makes of it.
template <class T, class F> void each(const uint8_t* from, uint32_t count, uint32_t flip, uint8_t* to, F&& argb) {
    for (uint32_t n = 0; n < count; ++n) {
        T v;
        std::memcpy(&v, from + size_t(n) * sizeof v, sizeof v);
        const uint32_t out = argb(uint32_t(v)) ^ flip;
        std::memcpy(to + size_t(n) * 4, &out, 4);
    }
}
// A word of 32 bits for two texels: argb(word, which of the two).
template <class F> void pairs(const uint8_t* from, uint32_t count, uint32_t flip, uint8_t* to, F&& argb) {
    for (uint32_t n = 0; n < count; ++n) {
        uint32_t v;
        std::memcpy(&v, from + size_t(n / 2) * 4, 4);
        const uint32_t out = argb(v, n & 1) ^ flip;
        std::memcpy(to + size_t(n) * 4, &out, 4);
    }
}

}  // namespace

void convert_row(Bits bits, const uint8_t* from, uint32_t count, const RowOptions& o, uint8_t* to) {
    const uint32_t flip = o.flip;
    switch (bits) {
        case Bits::Y8: return each<uint8_t>(from, count, flip, to, [](uint32_t v) { return kOpaque | v * 0x010101; });
        case Bits::AY8: return each<uint8_t>(from, count, flip, to, [](uint32_t v) { return v * 0x01010101; });
        case Bits::A8: return each<uint8_t>(from, count, flip, to, [](uint32_t v) { return v << 24 | 0xFFFFFF; });
        case Bits::A8Y8: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return (v & 0xFF00) << 16 | (v & 0xFF) * 0x010101; });
        // Two channels, and each of them is there twice: measured.
        case Bits::G8B8: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { const uint32_t g = v >> 8, b = v & 0xFF; return pack(g, b, g, b); });
        case Bits::R8B8: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { const uint32_t r = v >> 8, b = v & 0xFF; return pack(r, r, b, b); });
        case Bits::A1R5G5B5: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(one(v >> 15), five(v >> 10), five(v >> 5), five(v)); });
        case Bits::X1R5G5B5: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(255, five(v >> 10), five(v >> 5), five(v)); });
        case Bits::A4R4G4B4: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(four(v >> 12), four(v >> 8), four(v >> 4), four(v)); });
        case Bits::R5G6B5: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(255, five(v >> 11), six(v >> 5), five(v)); });
        case Bits::R6G5B5: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(255, six(v >> 10), five(v >> 5), five(v)); });
        case Bits::R5G5B5A1: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(one(v), five(v >> 11), five(v >> 6), five(v >> 1)); });
        case Bits::R4G4B4A4: return each<uint16_t>(from, count, flip, to, [](uint32_t v) { return pack(four(v), four(v >> 12), four(v >> 8), four(v >> 4)); });
        case Bits::A8R8G8B8:
            if (flip) return each<uint32_t>(from, count, flip, to, [](uint32_t v) { return v; });
            std::memcpy(to, from, size_t(count) * 4);
            return;
        case Bits::X8R8G8B8: return each<uint32_t>(from, count, flip, to, [](uint32_t v) { return v | kOpaque; });
        case Bits::A8B8G8R8: return each<uint32_t>(from, count, flip, to, [](uint32_t v) { return (v & 0xFF00FF00) | (v >> 16 & 0xFF) | (v & 0xFF) << 16; });
        case Bits::B8G8R8A8: return each<uint32_t>(from, count, flip, to, [](uint32_t v) { return v << 24 | (v & 0xFF00) << 8 | (v >> 8 & 0xFF00) | v >> 24; });
        case Bits::R8G8B8A8: return each<uint32_t>(from, count, flip, to, [](uint32_t v) { return v << 24 | v >> 8; });
        case Bits::Index8: {
            const uint32_t* const palette = o.palette;
            return each<uint8_t>(from, count, flip, to, [palette](uint32_t v) { return palette[v]; });
        }
        // Y, Cb and Cr stay what they are, in red, green and blue: the console filters them so and makes RGB of the pixel at its very end (kControl0, bits 28 to 31).
        case Bits::YUY2: return pairs(from, count, flip, to, [](uint32_t v, uint32_t second) { return pack(255, v >> (16 * second) & 0xFF, v >> 8 & 0xFF, v >> 24); });
        case Bits::UYVY: return pairs(from, count, flip, to, [](uint32_t v, uint32_t second) { return pack(255, v >> (16 * second + 8) & 0xFF, v & 0xFF, v >> 16 & 0xFF); });
        case Bits::A4V6YB6A4U6YA6: return pairs(from, count, flip, to, [](uint32_t v, uint32_t second) { return pack(four(v >> (16 * second + 12)), six(v >> (16 * second)), six(v >> 6), six(v >> 22)); });
        case Bits::Y16:
        case Bits::Depth16: std::memcpy(to, from, size_t(count) * 2); return;
        case Bits::YB16YA16: std::memcpy(to, from, size_t(count) * 4); return;
        case Bits::Depth24:
        case Bits::DepthFloat24:
        case Bits::DepthFloat16: return convert_depth_row(bits, from, count, to);
        case Bits::None:
        case Bits::Bc1:
        case Bits::Bc2:
        case Bits::Bc3: return;
    }
}

bool same_bytes(Bits bits, const RowOptions& o) { return (bits == Bits::A8R8G8B8 && !o.flip) || bits == Bits::Y16 || bits == Bits::Depth16 || bits == Bits::YB16YA16; }

}  // namespace nue::legacy::xbox::gfx::tex
