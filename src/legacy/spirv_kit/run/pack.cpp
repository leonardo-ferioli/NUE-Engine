// Several small numbers in one word: the pack and unpack functions of GLSL.std.450, and OpQuantizeToF16, which goes to a float of 16 bits and back.
#include "run/half.hpp"
#include "run/machine.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::spirv::detail {
namespace {

uint32_t normalized(uint32_t bits, bool is_signed, uint32_t size) {      // the nearest of the numbers that `size` bits have from 0 (or -1) to 1
    const float v = as_float(bits), scale = float((1u << (is_signed ? size - 1 : size)) - 1), low = is_signed ? -1.0f : 0.0f;
    const float inside = v >= 1.0f ? 1.0f : v > low ? v : std::isnan(v) ? 0.0f : low;
    return uint32_t(int32_t(std::nearbyint(inside * scale))) & ((1u << size) - 1);
}
uint32_t expanded(uint32_t word, bool is_signed, uint32_t size) {
    if (!is_signed) return as_bits(float(word) / float((1u << size) - 1));
    const int32_t v = int32_t(word << (32 - size)) >> (32 - size);
    return as_bits(std::max(float(v) / float((1u << (size - 1)) - 1), -1.0f));
}

}  // namespace

void Machine::quantize(const Instruction& in) {
    const uint32_t *a = arg(in, 1), n = width(in.type);
    uint32_t* r = out(in);
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t half = to_half(a[i]);
        r[i] = from_half(half & 0x7c00 ? half : half & 0x8000);              // one too small for a normal number becomes 0
    }
}

bool Machine::packed(const Instruction& in, uint32_t function) {
    if (function < GPackSnorm4x8 || function > GUnpackUnorm4x8) return false;
    const uint32_t* a = arg(in, 3);
    uint32_t* r = out(in);
    const auto pack = [&](uint32_t count, auto f) {
        uint32_t word = 0;
        for (uint32_t i = 0; i < count; ++i) word |= f(a[i]) << i * (32 / count);
        *r = word;
        return true;
    };
    const auto unpack = [&](uint32_t count, auto f) {
        const uint32_t size = 32 / count, word = *a;
        for (uint32_t i = 0; i < count; ++i) r[i] = f(word >> i * size & ((1u << size) - 1));
        return true;
    };
    switch (function) {
        case GPackSnorm4x8: return pack(4, [](uint32_t v) { return normalized(v, true, 8); });
        case GPackUnorm4x8: return pack(4, [](uint32_t v) { return normalized(v, false, 8); });
        case GPackSnorm2x16: return pack(2, [](uint32_t v) { return normalized(v, true, 16); });
        case GPackUnorm2x16: return pack(2, [](uint32_t v) { return normalized(v, false, 16); });
        case GPackHalf2x16: return pack(2, to_half);
        case GUnpackSnorm4x8: return unpack(4, [](uint32_t v) { return expanded(v, true, 8); });
        case GUnpackUnorm4x8: return unpack(4, [](uint32_t v) { return expanded(v, false, 8); });
        case GUnpackSnorm2x16: return unpack(2, [](uint32_t v) { return expanded(v, true, 16); });
        case GUnpackUnorm2x16: return unpack(2, [](uint32_t v) { return expanded(v, false, 16); });
        case GUnpackHalf2x16: return unpack(2, from_half);
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
