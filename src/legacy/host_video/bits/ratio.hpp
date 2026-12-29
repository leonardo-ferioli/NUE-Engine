// A fraction in lowest terms, as StreamInfo has them. 0 / 0 when one side is 0: nothing is said.
#pragma once
#include <cstdint>
#include <numeric>

namespace nue::legacy::host_video {

inline void set_ratio(uint64_t numerator, uint64_t denominator, uint32_t& out_numerator, uint32_t& out_denominator) {
    out_numerator = out_denominator = 0;
    if (numerator == 0 || denominator == 0) return;
    const uint64_t common = std::gcd(numerator, denominator);
    numerator /= common;
    denominator /= common;
    while (numerator > UINT32_MAX || denominator > UINT32_MAX) {                 // only numbers that no film has
        numerator >>= 1;
        denominator >>= 1;
    }
    if (numerator == 0 || denominator == 0) return;
    out_numerator = uint32_t(numerator);
    out_denominator = uint32_t(denominator);
}

}  // namespace nue::legacy::host_video
