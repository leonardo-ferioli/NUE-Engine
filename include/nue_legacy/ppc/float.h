// Scalar floating point where the processor and the host differ. Written for the generated code (code.h includes it); the interpreters of tests may use it too.
// Owner: package ppc-float. Compile with -ffp-contract=off: what the guest did not fuse must not be fused.
#pragma once
#include "nue_legacy/ppc/types.h"

namespace nue::legacy::ppc {

// lfs and stfs move 32 bits; they do not compute. A conversion by the host quiets a signalling NaN, so those keep their bits by hand.
inline double ppc_from_single(uint32_t bits) {
    if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu)) [[unlikely]] {
        const uint64_t d = uint64_t(bits & 0x80000000u) << 32 | 0x7FF0000000000000ull | uint64_t(bits & 0x007FFFFFu) << 29;
        double v;
        std::memcpy(&v, &d, sizeof v);
        return v;
    }
    float f;
    std::memcpy(&f, &bits, sizeof f);
    return double(f);
}
inline uint32_t ppc_to_single(double value) {
    uint64_t d;
    std::memcpy(&d, &value, sizeof d);
    if ((d & 0x7FF0000000000000ull) == 0x7FF0000000000000ull && (d & 0x000FFFFFFFFFFFFFull)) [[unlikely]]
        return uint32_t(d >> 32 & 0x80000000u) | 0x7F800000u | uint32_t(d >> 29 & 0x007FFFFFu);
    const float f = float(value);
    uint32_t bits;
    std::memcpy(&bits, &f, sizeof bits);
    return bits;
}
// fadds and the rest: the operation in double, one rounding to single.
inline double ppc_single(double value) { return double(float(value)); }

}  // namespace nue::legacy::ppc
