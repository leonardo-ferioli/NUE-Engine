// A loop for each type and number of components, so that nothing is decided per vertex.
#include "vertex/formats.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <type_traits>

namespace nue::legacy::xbox::gfx::vtx {
namespace {

constexpr std::array<float, 256> make_bytes() {
    std::array<float, 256> table{};
    for (int n = 0; n < 256; ++n) table[size_t(n)] = float(n) / 255.0f;
    return table;
}
constexpr auto kByte = make_bytes();

using Element = float[4];

template <class Read> void each(const uint8_t* from, uint32_t stride, uint32_t count, float* to, uint32_t step, Read read) {
    for (; count; --count, from += stride, to += step) {
        Element v{0, 0, 0, 1};
        read(from, v);
        std::memcpy(to, v, sizeof v);
    }
}

// Calls `f` with the number of components as a constant.
template <class F> void with_count(unsigned components, F&& f) {
    switch (components) {
        case 1: f(std::integral_constant<unsigned, 1>()); break;
        case 2: f(std::integral_constant<unsigned, 2>()); break;
        case 3: f(std::integral_constant<unsigned, 3>()); break;
        default: f(std::integral_constant<unsigned, 4>()); break;
    }
}

int16_t short_at(const uint8_t* p) { int16_t v; std::memcpy(&v, p, 2); return v; }

// The field of `bits` bits at `first`, with its sign.
int32_t signed_field(uint32_t word, unsigned first, unsigned bits) { return int32_t(word << (32 - first - bits)) >> (32 - bits); }

}  // namespace

ElementFormat element_format(uint32_t word) {
    ElementFormat f;
    f.type = ElementType(word & 15);
    f.components = uint8_t(word >> 4 & 15);
    f.stride = word >> 8;
    if (!f.components) return f;
    const uint32_t count = std::min<uint32_t>(f.components, 4);
    switch (f.type) {
        case ElementType::ColorBytes: f.bytes = 4; break;
        case ElementType::Bytes: f.bytes = uint8_t(count); break;
        case ElementType::NormalShorts: case ElementType::Shorts: f.bytes = uint8_t(2 * count); break;
        case ElementType::Floats: f.bytes = f.components == 7 ? 12 : uint8_t(4 * count); break;
        case ElementType::Packed: f.bytes = 4; break;
        default: f.known = false; f.components = 0; break;
    }
    return f;
}

void convert_elements(const ElementFormat& format, const uint8_t* from, uint32_t stride, uint32_t count, float* to, uint32_t step) {
    switch (format.type) {
        case ElementType::Floats:
            if (format.components == 7) return each(from, stride, count, to, step, [](const uint8_t* p, Element& v) { std::memcpy(v, p, 8); std::memcpy(v + 3, p + 8, 4); });
            return with_count(format.components, [&](auto n) { each(from, stride, count, to, step, [](const uint8_t* p, Element& v) { std::memcpy(v, p, 4 * decltype(n)::value); }); });
        case ElementType::ColorBytes:
            return each(from, stride, count, to, step, [](const uint8_t* p, Element& v) { v[0] = kByte[p[2]]; v[1] = kByte[p[1]]; v[2] = kByte[p[0]]; v[3] = kByte[p[3]]; });
        case ElementType::Bytes:
            return with_count(format.components, [&](auto n) {
                each(from, stride, count, to, step, [](const uint8_t* p, Element& v) { for (unsigned c = 0; c < decltype(n)::value; ++c) v[c] = kByte[p[c]]; });
            });
        case ElementType::Shorts:
            return with_count(format.components, [&](auto n) {
                each(from, stride, count, to, step, [](const uint8_t* p, Element& v) { for (unsigned c = 0; c < decltype(n)::value; ++c) v[c] = float(short_at(p + 2 * c)); });
            });
        case ElementType::NormalShorts:
            return with_count(format.components, [&](auto n) {
                each(from, stride, count, to, step, [](const uint8_t* p, Element& v) {
                    for (unsigned c = 0; c < decltype(n)::value; ++c) v[c] = std::max(-1.0f, float(short_at(p + 2 * c)) / 32767.0f);
                });
            });
        case ElementType::Packed:
            return each(from, stride, count, to, step, [](const uint8_t* p, Element& v) {
                uint32_t word;
                std::memcpy(&word, p, 4);
                v[0] = std::max(-1.0f, float(signed_field(word, 0, 11)) / 1023.0f);
                v[1] = std::max(-1.0f, float(signed_field(word, 11, 11)) / 1023.0f);
                v[2] = std::max(-1.0f, float(signed_field(word, 22, 10)) / 511.0f);
            });
    }
}

}  // namespace nue::legacy::xbox::gfx::vtx
