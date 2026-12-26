// Tables of the transform that XMA and WMA 1 / 2 share.
#pragma once

#include <cstdint>
#include <vector>

namespace nuea {

constexpr double kPi = 3.14159265358979323846;

// Tables of the transform and the window of one length (128, 256, ... 2048), made the first time that length is asked for and kept.
struct WmaTransform {
    uint32_t len;
    std::vector<float> rot;                                        // sqrt(2/L) e^(-i pi (n + 1/8) / L), four re, four im, ... : both rotations
    std::vector<float> tw;                                         // w^p, w^2p, w^3p of every pass in the order of use: vectors in the first one, numbers in the others
    std::vector<float> rise, fall;                                 // halves of the sine window of `len` samples
    explicit WmaTransform(uint32_t length);
};
const WmaTransform& wma_transform(uint32_t length);

}  // namespace nuea
