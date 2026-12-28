// The functions of GLSL.std.450. Those that a processor does not have as one exact instruction are worked out in double precision and rounded once, so that every
// machine gives the same answer; a graphics card is allowed to be further from it (the README says how far).
#include "isa/opcodes.hpp"
#include "run/machine.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace nue::legacy::spirv::detail {
namespace {

// Of two, the one that is a number (NMin, NMax); FMin and FMax leave it open and do the same here.
float smaller(float a, float b) { return std::isnan(a) ? b : std::isnan(b) ? a : b < a ? b : a; }
float larger(float a, float b) { return std::isnan(a) ? b : std::isnan(b) ? a : a < b ? b : a; }

float whole(uint32_t function, float x) {
    switch (function) {
        case GTrunc: return std::trunc(x);
        case GFloor: return std::floor(x);
        case GCeil: return std::ceil(x);
        case GFract: return x - std::floor(x);
        default: return std::nearbyint(x);                    // Round and RoundEven: the even one of two that are as near
    }
}

double curve(uint32_t function, double x) {
    switch (function) {
        case GRadians: return x * std::numbers::pi / 180;
        case GDegrees: return x * 180 / std::numbers::pi;
        case GSin: return std::sin(x);
        case GCos: return std::cos(x);
        case GTan: return std::tan(x);
        case GAsin: return std::asin(x);
        case GAcos: return std::acos(x);
        case GAtan: return std::atan(x);
        case GSinh: return std::sinh(x);
        case GCosh: return std::cosh(x);
        case GTanh: return std::tanh(x);
        case GAsinh: return std::asinh(x);
        case GAcosh: return std::acosh(x);
        case GAtanh: return std::atanh(x);
        case GExp: return std::exp(x);
        case GLog: return std::log(x);
        case GExp2: return std::exp2(x);
        case GLog2: return std::log2(x);
        case GSqrt: return std::sqrt(x);
        default: return 1 / std::sqrt(x);                     // InverseSqrt
    }
}

}  // namespace

bool Machine::extended(const Instruction& in) {
    if (in.op == OpQuantizeToF16) { quantize(in); return true; }
    if (in.op != OpExtInst) return false;
    if (in.args[0] != p_.glsl) return true;                   // a set that says nothing about results
    const uint32_t function = in.args[1], n = width(in.type);
    const auto x = [&](uint32_t which, uint32_t i) { return as_float(arg(in, which + 2)[i]); };      // argument of the function, counted from 1
    const auto each = [&](auto f) {
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = as_bits(float(f(i)));
        return true;
    };
    switch (function) {
        case GRound: case GRoundEven: case GTrunc: case GFloor: case GCeil: case GFract: return each([&](uint32_t i) { return whole(function, x(1, i)); });
        case GFAbs: return each([&](uint32_t i) { return std::fabs(x(1, i)); });
        case GFSign: return each([&](uint32_t i) { const float v = x(1, i); return v > 0 ? 1.0f : v < 0 ? -1.0f : 0.0f; });
        case GRadians: case GDegrees: case GSin: case GCos: case GTan: case GAsin: case GAcos: case GAtan: case GSinh: case GCosh: case GTanh: case GAsinh: case GAcosh:
        case GAtanh: case GExp: case GLog: case GExp2: case GLog2: case GSqrt: case GInverseSqrt: return each([&](uint32_t i) { return curve(function, x(1, i)); });
        case GAtan2: return each([&](uint32_t i) { return std::atan2(double(x(1, i)), double(x(2, i))); });
        case GPow: return each([&](uint32_t i) {              // cards raise 2 to y times log2(x), and there is no such logarithm
            const float base = x(1, i), y = x(2, i);
            if (base < 0 || (base == 0 && y <= 0)) note(in, std::to_string(base) + " to the power of " + std::to_string(y));
            return base < 0 ? double(NAN) : std::pow(double(base), double(y));
        });
        case GFMin: case GNMin: return each([&](uint32_t i) { return smaller(x(1, i), x(2, i)); });
        case GFMax: case GNMax: return each([&](uint32_t i) { return larger(x(1, i), x(2, i)); });
        case GFClamp: case GNClamp: return each([&](uint32_t i) { return smaller(larger(x(1, i), x(2, i)), x(3, i)); });
        case GFMix: return each([&](uint32_t i) { return x(1, i) * (1 - x(3, i)) + x(2, i) * x(3, i); });
        case GStep: return each([&](uint32_t i) { return x(2, i) < x(1, i) ? 0.0f : 1.0f; });
        case GSmoothStep: return each([&](uint32_t i) {
            const float t = std::clamp((x(3, i) - x(1, i)) / (x(2, i) - x(1, i)), 0.0f, 1.0f);
            return t * t * (3 - 2 * t);
        });
        case GFma: return each([&](uint32_t i) { return std::fma(x(1, i), x(2, i), x(3, i)); });
        case GLdexp: return each([&](uint32_t i) { return std::ldexp(x(1, i), int(std::clamp(int32_t(arg(in, 4)[i]), -1000, 1000))); });
        default: break;
    }
    if (extended_integers(in, function) || extended_vectors(in, function) || packed(in, function) || extended_matrices(in, function)) return true;
    const char* name = isa::name_of('x', function);
    fail(in, std::string(name ? name : "a function") + " is not known to the evaluator");
}

bool Machine::extended_integers(const Instruction& in, uint32_t function) {
    const uint32_t n = width(in.type);
    const auto each = [&](auto f) {
        uint32_t* r = out(in);
        for (uint32_t i = 0; i < n; ++i) r[i] = uint32_t(f(i));
        return true;
    };
    const auto u = [&](uint32_t which, uint32_t i) { return arg(in, which + 2)[i]; };
    const auto s = [&](uint32_t which, uint32_t i) { return int32_t(arg(in, which + 2)[i]); };
    switch (function) {
        case GSAbs: return each([&](uint32_t i) { return s(1, i) < 0 ? 0u - u(1, i) : u(1, i); });
        case GSSign: return each([&](uint32_t i) { return s(1, i) > 0 ? 1 : s(1, i) < 0 ? -1 : 0; });
        case GUMin: return each([&](uint32_t i) { return std::min(u(1, i), u(2, i)); });
        case GUMax: return each([&](uint32_t i) { return std::max(u(1, i), u(2, i)); });
        case GSMin: return each([&](uint32_t i) { return std::min(s(1, i), s(2, i)); });
        case GSMax: return each([&](uint32_t i) { return std::max(s(1, i), s(2, i)); });
        case GUClamp: return each([&](uint32_t i) { return std::min(std::max(u(1, i), u(2, i)), u(3, i)); });
        case GSClamp: return each([&](uint32_t i) { return std::min(std::max(s(1, i), s(2, i)), s(3, i)); });
        case GFindILsb: return each([&](uint32_t i) { return u(1, i) ? std::countr_zero(u(1, i)) : -1; });
        case GFindUMsb: return each([&](uint32_t i) { return 31 - std::countl_zero(u(1, i)); });                                          // -1 for 0
        case GFindSMsb: return each([&](uint32_t i) { return 31 - std::countl_zero(s(1, i) < 0 ? ~u(1, i) : u(1, i)); });                 // -1 for 0 and -1
        default: return false;
    }
}

}  // namespace nue::legacy::spirv::detail
