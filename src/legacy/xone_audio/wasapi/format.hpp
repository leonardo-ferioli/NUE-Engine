// WAVEFORMATEX and WAVEFORMATEXTENSIBLE as titles write them, and their samples as floats.
#pragma once
#include "nue_legacy/xone/com.hpp"

namespace nue::legacy::xone::audio {

#pragma pack(push, 1)
struct WaveFormat { uint16_t tag, channels; uint32_t rate, bytes_per_second; uint16_t align, bits, extra; };
struct WaveFormatExtensible { WaveFormat basic; uint16_t valid_bits; uint32_t speakers; Guid kind; };
#pragma pack(pop)
static_assert(sizeof(WaveFormat) == 18 && sizeof(WaveFormatExtensible) == 40);
enum : uint16_t { kPcm = 1, kFloat = 3, kExtensible = 0xFFFE };

struct Samples {
    enum class Kind : uint8_t { U8, S16, S24, S32, F32 } kind;
    uint32_t channels, rate, frame_bytes;
};
bool parse(const WaveFormat& f, Samples& out);              // false: it contradicts itself, or it is not plain samples
void to_float(const Samples& from, const void* in, float* out, uint32_t frames);

WaveFormatExtensible mix_format(uint32_t channels);         // what the title is told to use: floats at 48,000 Hz

}  // namespace nue::legacy::xone::audio
