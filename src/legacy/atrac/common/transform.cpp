// A cosine transform of type IV through a complex Fourier transform of half its size: pair the numbers from both ends, turn them, transform, turn again.
#include "transform.hpp"
#include <cmath>
#include <numbers>

namespace nue::legacy::atrac {

CosineTransform::CosineTransform(uint32_t size) : size_(size) {
    const uint32_t half = size / 2;
    for (uint32_t i = 0; i < half; ++i) {
        uint32_t mirrored = 0;
        for (uint32_t bit = 1; bit < half; bit *= 2) mirrored = mirrored * 2 + ((i & bit) != 0 ? 1 : 0);
        order_[i] = static_cast<uint8_t>(mirrored);
        const double angle = std::numbers::pi * (8.0 * i + 1.0) / (8.0 * size);
        outer_[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
    }
    for (uint32_t i = 0; i < half / 2; ++i) {
        const double angle = 2.0 * std::numbers::pi * i / half;
        inner_[i] = {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle))};
    }
}

const CosineTransform& CosineTransform::of(uint32_t size) {
    static const CosineTransform of16(16), of128(128), of256(256);
    return size == 16 ? of16 : size == 128 ? of128 : of256;
}

void CosineTransform::dct4(const float* in, float* out) const {
    const uint32_t half = size_ / 2;
    std::array<float, kMost / 2> re, im;
    for (uint32_t i = 0; i < half; ++i) {
        const float a = in[2 * i], b = in[size_ - 1 - 2 * i];
        const Turn turn = outer_[i];
        re[order_[i]] = a * turn.c + b * turn.s;
        im[order_[i]] = b * turn.c - a * turn.s;
    }
    for (uint32_t span = 1; span < half; span *= 2) {
        const uint32_t step = half / (2 * span);
        for (uint32_t start = 0; start < half; start += 2 * span) {
            for (uint32_t i = 0; i < span; ++i) {
                const Turn turn = inner_[i * step];
                const uint32_t low = start + i, high = low + span;
                const float x = re[high] * turn.c + im[high] * turn.s, y = im[high] * turn.c - re[high] * turn.s;
                re[high] = re[low] - x;
                im[high] = im[low] - y;
                re[low] += x;
                im[low] += y;
            }
        }
    }
    for (uint32_t i = 0; i < half; ++i) {
        const Turn turn = outer_[i];
        out[2 * i] = re[i] * turn.c + im[i] * turn.s;
        out[size_ - 1 - 2 * i] = re[i] * turn.s - im[i] * turn.c;
    }
}

void CosineTransform::inverse_mdct(const float* in, float* out) const {
    std::array<float, kMost> lines;
    dct4(in, lines.data());
    const uint32_t half = size_ / 2;
    for (uint32_t i = 0; i < half; ++i) out[i] = lines[half + i];
    for (uint32_t i = 0; i < size_; ++i) out[half + i] = -lines[size_ - 1 - i];
    for (uint32_t i = 0; i < half; ++i) out[half + size_ + i] = -lines[i];
}

}  // namespace nue::legacy::atrac
