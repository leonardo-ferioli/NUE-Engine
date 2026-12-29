// Depths that no format of the renderer holds as they are: 24 bits beside a stencil that is not read, and the chip's own two floating formats.
#include "texture/convert.hpp"

#include "fragment/texture_view.hpp"

#include <cstring>

namespace nue::legacy::xbox::gfx::tex {
namespace {

float float_of(uint32_t bits) {
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}
template <class T, class F> void each(const uint8_t* from, uint32_t count, uint8_t* to, F&& part) {
    for (uint32_t n = 0; n < count; ++n) {
        T v;
        std::memcpy(&v, from + size_t(n) * sizeof v, sizeof v);
        const float out = part(uint32_t(v));
        std::memcpy(to + size_t(n) * 4, &out, 4);
    }
}

}  // namespace

// A float has the 24 bits: times the maximum and rounded, every value comes back.
float depth24(uint32_t value) { return float(value & 0xFFFFFF) / frag::kDepthMaximum24; }

// Eight bits of exponent and sixteen of mantissa: the bits of an ordinary float without its sign and its last seven. The exponent FF would be infinity or no number at
// all, and a comparison with that is never true: it counts as the greatest depth there is.
float depth_float24(uint32_t value) {
    const uint32_t bits = (value & 0xFFFFFF) << 7;
    return float_of((bits & 0x7F800000) == 0x7F800000 ? 0x7F7FFFFFu : bits) / frag::kDepthMaximumFloat24;
}

// Four bits of exponent and twelve of mantissa; the least exponent is 2 to the -7, and 0 is 0.
float depth_float16(uint32_t value) { return (value & 0xFFFF) ? float_of(((value & 0xFFFF) << 11) + 0x3C000000) / frag::kDepthMaximumFloat16 : 0.0f; }

void convert_depth_row(Bits bits, const uint8_t* from, uint32_t count, uint8_t* to) {
    switch (bits) {
        case Bits::Depth24: return each<uint32_t>(from, count, to, [](uint32_t v) { return depth24(v >> 8); });
        case Bits::DepthFloat24: return each<uint32_t>(from, count, to, [](uint32_t v) { return depth_float24(v >> 8); });
        case Bits::DepthFloat16: return each<uint16_t>(from, count, to, depth_float16);
        default: return;
    }
}

}  // namespace nue::legacy::xbox::gfx::tex
