// The cosine transform behind the filter banks: ATRAC3plus takes 128 lines per band and 16 bands, ATRAC3 256 lines per band.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::atrac {

class CosineTransform {
public:
    static constexpr uint32_t kMost = 256;

    explicit CosineTransform(uint32_t size);            // a power of two from 4 to kMost
    static const CosineTransform& of(uint32_t size);    // 16, 128 and 256, made once

    // out[k] = sum over n of in[n] cos(pi / size (n + 1/2)(k + 1/2)); `out` is not `in`
    void dct4(const float* in, float* out) const;
    // size lines -> 2 size samples, not windowed: out[n] = sum over k of in[k] cos(pi / (4 size) (2n + 1 + size)(2k + 1))
    void inverse_mdct(const float* in, float* out) const;

private:
    struct Turn { float c = 1, s = 0; };                // a rotation by -angle: c = cos, s = sin
    uint32_t size_;
    std::array<uint8_t, kMost / 2> order_{};            // bit reversal
    std::array<Turn, kMost / 2> outer_{};               // before and after the complex transform of half the size
    std::array<Turn, kMost / 4> inner_{};               // inside it
};

}  // namespace nue::legacy::atrac
