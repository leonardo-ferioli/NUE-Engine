#include "joint_stereo.hpp"
#include <cmath>

namespace nue::legacy::atrac::three {
namespace {
constexpr uint32_t kRamp = 8;                           // samples in which one mix goes over into another

// Left is one unit times the first number plus the other times the second; right is what is missing to twice the first unit. In between, the numbers go over; once there, the matrices
// 2 and 3 both mean sum and difference.
struct Pair { float one, two; };
constexpr Pair kMatrix[4] = {{0, 2}, {2, 2}, {0, 0}, {1, 1}};
Pair steady(uint32_t matrix) { return kMatrix[matrix == 2 ? 3 : matrix]; }
Pair between(Pair from, Pair to, uint32_t sample) {
    const float part = static_cast<float>(sample) / kRamp;
    return {from.one + part * (to.one - from.one), from.two + part * (to.two - from.two)};
}

// The loudness of the two sides: together they keep their power.
Pair sides(uint32_t weight, bool other_side) {
    if (weight == 7) return {1, 1};
    const float low = static_cast<float>(weight) / 7.0f, high = std::sqrt(2.0f - low * low);
    return other_side ? Pair{high, low} : Pair{low, high};
}
}  // namespace

void JointStereo::read(BitReader& in) {
    before_ = now_;
    now_ = next_;
    next_.other_side = in.flag();
    next_.weight = static_cast<uint8_t>(in.take(3));
    for (uint8_t& matrix : next_.matrix) matrix = static_cast<uint8_t>(in.take(2));
}

void JointStereo::run(float* one, float* two) const {
    for (uint32_t band = 0; band < kBands; ++band) {
        const uint32_t from = before_.matrix[band], to = now_.matrix[band];
        for (uint32_t i = 0; i < kBandLines; ++i) {
            const Pair mix = from != to && i < kRamp ? between(kMatrix[from], kMatrix[to], i) : steady(to);
            const float a = one[band * kBandLines + i], b = two[band * kBandLines + i];
            const float left = a * mix.one + b * mix.two;
            one[band * kBandLines + i] = left;
            two[band * kBandLines + i] = 2.0f * a - left;
        }
    }
    if (before_.weight == 7 && now_.weight == 7) return;
    const Pair from = sides(before_.weight, before_.other_side), to = sides(now_.weight, now_.other_side);
    for (uint32_t band = 1; band < kBands; ++band) {                            // the lowest band is never weighted
        for (uint32_t i = 0; i < kBandLines; ++i) {
            const Pair side = i < kRamp ? between(from, to, i) : to;
            one[band * kBandLines + i] *= side.one;
            two[band * kBandLines + i] *= side.two;
        }
    }
}

}  // namespace nue::legacy::atrac::three
