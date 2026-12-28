// The functions of GLSL.std.450 that take a vector as a whole, and those with two results. Sums are made in double precision and rounded once.
#include "run/machine.hpp"

#include <algorithm>
#include <cmath>

namespace nue::legacy::spirv::detail {

// A number in two pieces: Modf's fraction and whole part, Frexp's fraction and power of 2. The second goes behind the first (the Struct forms) or where a pointer says.
void Machine::split(const Instruction& in, uint32_t function) {
    const uint32_t *a = arg(in, 3), n = width(p_.ids[in.args[2]].type);
    uint32_t* r = out(in);
    std::array<uint32_t, 4> second{};
    for (uint32_t i = 0; i < n; ++i) {
        const float v = as_float(a[i]);
        if (function == GModf || function == GModfStruct) {
            const float whole = std::trunc(v);
            r[i] = as_bits(std::copysign(std::isinf(v) ? 0.0f : v - whole, v));
            second[i] = as_bits(whole);
        } else {
            int exponent = 0;
            r[i] = as_bits(std::frexp(v, &exponent));
            second[i] = uint32_t(std::isfinite(v) ? exponent : 0);
        }
    }
    if (function == GModf || function == GFrexp) write(in, arg(in, 4), p_.type_of(in.args[3]).element, second.data());
    else std::copy_n(second.begin(), n, r + n);
}

bool Machine::extended_vectors(const Instruction& in, uint32_t function) {
    if (function == GModf || function == GModfStruct || function == GFrexp || function == GFrexpStruct) { split(in, function); return true; }
    if (function < GLength || function > GRefract) return false;
    const uint32_t n = width(p_.ids[in.args[2]].type);
    const uint32_t *a = arg(in, 3), *b = in.args.size() > 3 ? arg(in, 4) : nullptr;
    uint32_t* r = out(in);
    const auto dot = [&](const uint32_t* v, const uint32_t* w) { double sum = 0; for (uint32_t i = 0; i < n; ++i) sum += double(as_float(v[i])) * as_float(w[i]); return sum; };
    switch (function) {
        case GLength: *r = as_bits(float(std::sqrt(dot(a, a)))); return true;
        case GDistance: {
            double sum = 0;
            for (uint32_t i = 0; i < n; ++i) { const double d = double(as_float(a[i])) - as_float(b[i]); sum += d * d; }
            *r = as_bits(float(std::sqrt(sum)));
            return true;
        }
        case GCross:
            for (uint32_t i = 0; i < 3; ++i) {
                const uint32_t j = (i + 1) % 3, k = (i + 2) % 3;
                r[i] = as_bits(as_float(a[j]) * as_float(b[k]) - as_float(b[j]) * as_float(a[k]));
            }
            return true;
        case GNormalize: {
            const double length = std::sqrt(dot(a, a));
            if (length == 0) note(in, "a vector of length 0");
            for (uint32_t i = 0; i < n; ++i) r[i] = as_bits(float(as_float(a[i]) / length));
            return true;
        }
        case GFaceForward: {                                  // N, I, Nref
            const bool towards = dot(arg(in, 5), b) < 0;
            for (uint32_t i = 0; i < n; ++i) r[i] = towards ? a[i] : a[i] ^ 0x80000000u;
            return true;
        }
        case GReflect: {                                      // I - 2 * dot(N, I) * N
            const double d = dot(b, a);
            for (uint32_t i = 0; i < n; ++i) r[i] = as_bits(float(as_float(a[i]) - 2 * d * as_float(b[i])));
            return true;
        }
        default: {                                            // Refract: I, N, eta
            const double eta = as_float(*arg(in, 5)), d = dot(b, a), k = 1 - eta * eta * (1 - d * d);
            for (uint32_t i = 0; i < n; ++i) r[i] = k < 0 ? 0u : as_bits(float(eta * as_float(a[i]) - (eta * d + std::sqrt(k)) * as_float(b[i])));
            return true;
        }
    }
}

}  // namespace nue::legacy::spirv::detail
