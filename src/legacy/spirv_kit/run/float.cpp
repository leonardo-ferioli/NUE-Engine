// Floating point: single precision, each operation rounded by itself to the nearest, no fused ones, denormals kept. Hardware may be less exact; a translator's test
// wants to know what the module says.
#include "run/machine.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nue::legacy::spirv::detail {
namespace {

// The nearest integer towards 0, as Direct3D and most hardware do outside the range: the nearest number that fits, 0 for no number. `fits`: whether SPIR-V says so too.
uint32_t to_unsigned(float v, bool& fits) {
    fits = v > -1.0f && v < 4294967296.0f;
    return v >= 4294967296.0f ? 0xffffffffu : v > 0 ? uint32_t(v) : 0;
}
uint32_t to_signed(float v, bool& fits) {
    fits = v >= -2147483648.0f && v < 2147483648.0f;
    if (std::isnan(v)) return 0;
    return uint32_t(v >= 2147483648.0f ? std::numeric_limits<int32_t>::max() : v < -2147483648.0f ? std::numeric_limits<int32_t>::min() : int32_t(v));
}

float modulo(float a, float b) {                              // the sign of the divisor
    const float r = std::fmod(a, b);
    return r != 0 && std::signbit(r) != std::signbit(b) ? r + b : r;
}

}  // namespace

bool Machine::floats(const Instruction& in) {
    const uint32_t n = in.type ? width(in.type) : 0;
    const auto each = [&](auto f) {
        const uint32_t *a = arg(in, 1), *b = arg(in, 2);
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = as_bits(f(as_float(a[i]), as_float(b[i])));
        return true;
    };
    const auto convert = [&](auto f) {
        const uint32_t* a = arg(in, 1);
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = f(a[i]);
        return true;
    };
    const auto whole = [&](auto f) {
        return convert([&](uint32_t bits) {
            bool fits = true;
            const uint32_t v = f(as_float(bits), fits);
            if (!fits) note(in, std::to_string(as_float(bits)) + " does not fit the integer");
            return v;
        });
    };
    switch (in.op) {
        case OpFAdd: return each([](float a, float b) { return a + b; });
        case OpFSub: return each([](float a, float b) { return a - b; });
        case OpFMul: return each([](float a, float b) { return a * b; });
        case OpFDiv: return each([](float a, float b) { return a / b; });
        case OpFRem: return each([](float a, float b) { return std::fmod(a, b); });
        case OpFMod: return each(modulo);
        case OpFNegate: return convert([](uint32_t bits) { return bits ^ 0x80000000u; });
        case OpVectorTimesScalar: {
            const uint32_t* a = arg(in, 1);
            const float s = as_float(*arg(in, 2));
            uint32_t* r = out(in);
            for (uint32_t i = 0; i < n; ++i) r[i] = as_bits(as_float(a[i]) * s);
            return true;
        }
        case OpDot: {                                         // from the first component to the last
            const uint32_t *a = arg(in, 1), *b = arg(in, 2), count = width(p_.ids[in.args[0]].type);
            float sum = as_float(a[0]) * as_float(b[0]);
            for (uint32_t i = 1; i < count; ++i) sum += as_float(a[i]) * as_float(b[i]);
            *out(in) = as_bits(sum);
            return true;
        }
        case OpConvertFToU: return whole(to_unsigned);
        case OpConvertFToS: return whole(to_signed);
        case OpConvertSToF: return convert([](uint32_t bits) { return as_bits(float(int32_t(bits))); });
        case OpConvertUToF: return convert([](uint32_t bits) { return as_bits(float(bits)); });
        case OpBitcast: return convert([](uint32_t bits) { return bits; });
        default: return false;
    }
}

// The change to the next pixel: of its own row or column for the fine ones, of the first row or column of the four for the others, which SPIR-V leaves to the hardware.
bool Machine::derivative(const Instruction& in) {
    if (in.op < OpDPdx || in.op > OpFwidthCoarse) return false;
    const uint32_t n = width(in.type);
    const uint32_t* a = arg(in, 1);
    std::array<float, 4> values{};
    for (uint32_t i = 0; i < n; ++i) values[i] = as_float(a[i]);
    if (stop_for_changes(values.data(), n)) return true;
    const uint32_t kind = (in.op - OpDPdx) % 3;               // in x, in y, both; then the same again, fine and coarse
    uint32_t* r = out(in);
    for (uint32_t i = 0; i < n; ++i) r[i] = as_bits(kind == 0 ? dx_[i] : kind == 1 ? dy_[i] : std::fabs(dx_[i]) + std::fabs(dy_[i]));
    return true;
}

}  // namespace nue::legacy::spirv::detail
