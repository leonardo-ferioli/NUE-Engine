// Tables of the transform in wma_common.hpp: one copy per length, only of the lengths in use.
#include "wma_transform.hpp"

#include <cmath>

namespace nuea {

WmaTransform::WmaTransform(uint32_t l) : len(l) {
    const uint32_t m = l / 2;
    rot.reserve(size_t(2) * m);
    for (uint32_t n = 0; n < m; n += 4)
        for (uint32_t part = 0; part < 2; ++part)
            for (uint32_t k = 0; k < 4; ++k) {
                const double a = -kPi * (n + k + 0.125) / double(l), g = std::sqrt(2.0 / double(l));
                rot.push_back(float(g * (part ? std::sin(a) : std::cos(a))));
            }
    for (uint32_t n = m; n > 4; n /= 4) {
        const uint32_t lanes = n == m ? 4 : 1;
        for (uint32_t p = n == m ? 0 : 1; p < n / 4; p += lanes)                   // p = 0 of the later passes: all of them 1
            for (uint32_t k = 1; k < 4; ++k)
                for (uint32_t part = 0; part < 2; ++part)
                    for (uint32_t i = 0; i < lanes; ++i) { const double a = -2.0 * kPi * double((p + i) * k) / double(n); tw.push_back(float(part ? std::sin(a) : std::cos(a))); }
    }
    tw.shrink_to_fit();
    for (uint32_t i = 0; i < m; ++i) {
        const double a = kPi * (i + 0.5) / (2.0 * l);
        rise.push_back(float(std::sin(a))); fall.push_back(float(std::cos(a)));
    }
    rise.shrink_to_fit(); fall.shrink_to_fit();
}

const WmaTransform& wma_transform(uint32_t length) {
    switch (length) {
    case 128: { static const WmaTransform t(128); return t; }
    case 256: { static const WmaTransform t(256); return t; }
    case 512: { static const WmaTransform t(512); return t; }
    case 1024: { static const WmaTransform t(1024); return t; }
    default: { static const WmaTransform t(2048); return t; }
    }
}

}  // namespace nuea
