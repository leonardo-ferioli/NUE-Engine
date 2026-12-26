#include "wasapi/format.hpp"

#include <algorithm>

namespace nue::legacy::xone::audio {
namespace {
constexpr Guid subtype(uint32_t tag) { return {tag, 0, 0x10, {0x80, 0, 0, 0xAA, 0, 0x38, 0x9B, 0x71}}; }
}  // namespace

bool parse(const WaveFormat& f, Samples& out) {
    uint32_t tag = f.tag;
    if (tag == kExtensible) {
        if (f.extra < sizeof(WaveFormatExtensible) - sizeof(WaveFormat)) return false;
        WaveFormatExtensible x;
        std::memcpy(&x, &f, sizeof x);
        tag = x.kind == subtype(kPcm) ? uint32_t(kPcm) : x.kind == subtype(kFloat) ? uint32_t(kFloat) : 0;
        if (x.valid_bits > f.bits) return false;
    }
    if (!f.channels || f.channels > 8 || f.rate < 8000 || f.rate > 384000 || f.align != f.channels * f.bits / 8 || f.bytes_per_second != f.rate * f.align) return false;
    out = {Samples::Kind::F32, f.channels, f.rate, f.align};
    if (tag == kFloat) return f.bits == 32;
    if (tag != kPcm) return false;
    switch (f.bits) {
        case 8: out.kind = Samples::Kind::U8; return true;
        case 16: out.kind = Samples::Kind::S16; return true;
        case 24: out.kind = Samples::Kind::S24; return true;
        case 32: out.kind = Samples::Kind::S32; return true;
        default: return false;
    }
}

void to_float(const Samples& from, const void* in, float* out, uint32_t frames) {
    const uint32_t n = frames * from.channels;
    const auto* p = static_cast<const uint8_t*>(in);
    switch (from.kind) {
        case Samples::Kind::F32: std::memcpy(out, in, size_t(n) * 4); break;
        case Samples::Kind::U8: for (uint32_t i = 0; i < n; ++i) out[i] = float(int(p[i]) - 128) / 128.0f; break;
        case Samples::Kind::S16: for (uint32_t i = 0; i < n; ++i) { int16_t v; std::memcpy(&v, p + 2 * i, 2); out[i] = float(v) / 32768.0f; } break;
        case Samples::Kind::S24: for (uint32_t i = 0; i < n; ++i) out[i] = float(int32_t(uint32_t(p[3 * i]) << 8 | uint32_t(p[3 * i + 1]) << 16 | uint32_t(p[3 * i + 2]) << 24)) / 2147483648.0f; break;
        case Samples::Kind::S32: for (uint32_t i = 0; i < n; ++i) { int32_t v; std::memcpy(&v, p + 4 * i, 4); out[i] = float(v) / 2147483648.0f; } break;
    }
}

WaveFormatExtensible mix_format(uint32_t channels) {
    WaveFormatExtensible x{};
    const uint16_t align = uint16_t(channels * 4);
    x.basic = {kExtensible, uint16_t(channels), 48000, 48000u * align, align, 32, 22};
    x.valid_bits = 32;
    x.speakers = channels == 8 ? 0x63F : channels == 6 ? 0x3F : 0x3;
    x.kind = subtype(kFloat);
    return x;
}

}  // namespace nue::legacy::xone::audio
