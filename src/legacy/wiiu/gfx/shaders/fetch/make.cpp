// GX2InitFetchShaderEx: microcode that loads the attributes of a vertex. The shape of the program (clauses of up to 16 fetches by semantic, then RETURN) is what GX2 writes;
// adapted from runtime/src/gx2/shader.cpp of the port of Tekken Tag Tournament 2 (https://github.com/Petexy/Tekken-Tag-2-Recompiled, commit 19ace6c), MIT, Copyright (c) 2026
// Petexy / Linexy; the text of the licence is in ../third_party/tekken/LICENSE.
#include "nue_legacy/wiiu/gfx/shaders.hpp"
#include "shaders/fetch/formats.hpp"
#include "shaders/microcode/isa.hpp"

#include <algorithm>

namespace nue::legacy::wiiu::latte {

static constexpr uint32_t kFetchesOfClause = 16, kTessellationBuffer = 16;
static uint32_t field(uint32_t value, uint32_t at, uint32_t count) { return microcode::bits(value, 0, count) << at; }

static uint32_t fetch_offset(size_t fetches) { return uint32_t(((fetches + kFetchesOfClause - 1) / kFetchesOfClause + 1) * 8 + 15) & ~15u; }
uint32_t fetch_shader_bytes(uint32_t attributes) { return fetch_offset(attributes) + attributes * 16; }

std::array<uint32_t, 2> fetch_shader_divisors(std::span<const AttribStream> streams) {
    std::array<uint32_t, 2> d{};
    for (const AttribStream& a : streams) {
        if (a.type != 1 || a.divisor <= 1 || a.divisor == d[0] || a.divisor == d[1]) continue;
        if (!d[0]) d[0] = a.divisor; else if (!d[1]) d[1] = a.divisor;
    }
    return d;
}

std::vector<uint8_t> make_fetch_shader(std::span<const AttribStream> streams) {
    const std::array<uint32_t, 2> divisors = fetch_shader_divisors(streams);
    std::vector<uint32_t> fetches;
    for (const AttribStream& a : streams) {
        const AttributeType* t = attribute_type(a.format);
        if (!t || a.buffer >= kTessellationBuffer) continue;                       // buffer 16 holds the parameters of tessellation, which nothing fetches
        uint32_t channel = 0;                                                      // of R0: vertex, instance / first rate, instance / second rate, instance
        if (a.type == 1) channel = a.divisor <= 1 ? 3 : a.divisor == divisors[0] ? 1 : a.divisor == divisors[1] ? 2 : 3;
        const uint32_t number = a.format & kAttributeScaled ? 2 : a.format & kAttributeInteger ? 1 : 0;
        fetches.push_back(field(microcode::tex::VTX_SEMANTIC, 0, 5) | field(a.type, 5, 2) | field(kAttributeBufferId + a.buffer, 8, 8) | field(channel, 24, 2) | field(t->bytes - 1u, 26, 6));
        fetches.push_back(field(a.location, 0, 8) | field(a.mask >> 24, 9, 3) | field(a.mask >> 16, 12, 3) | field(a.mask >> 8, 15, 3) | field(a.mask, 18, 3) |
                          field(t->data_format, 22, 6) | field(number, 28, 2) | field((a.format & kAttributeSigned) != 0, 30, 1));
        fetches.push_back(field(a.offset, 0, 16) | field(a.endian == 3 ? t->endian : a.endian, 16, 2) | field(1, 19, 1));      // 3: the format decides
        fetches.push_back(0);
    }
    const uint32_t count = uint32_t(fetches.size() / 4), from = fetch_offset(count);
    std::vector<uint32_t> words;
    for (uint32_t first = 0; first < count; first += kFetchesOfClause) {
        const uint32_t n = std::min(kFetchesOfClause, count - first) - 1;
        words.push_back((from + first * 16) / 8);
        words.push_back(field(n, 10, 3) | field(n >> 3, 19, 1) | field(microcode::cf::VTX_TC, 23, 7));
    }
    words.push_back(0);
    words.push_back(field(microcode::cf::RETURN, 23, 7) | 1u << 31);
    words.resize(from / 4);
    words.insert(words.end(), fetches.begin(), fetches.end());
    std::vector<uint8_t> out;
    out.reserve(words.size() * 4);
    for (const uint32_t w : words) for (uint32_t b = 0; b < 4; ++b) out.push_back(uint8_t(w >> b * 8));
    return out;
}

}  // namespace nue::legacy::wiiu::latte
