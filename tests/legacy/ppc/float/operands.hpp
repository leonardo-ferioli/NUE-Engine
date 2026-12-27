// Operands that matter: the edges of both formats, numbers whose rounding differs from mode to mode, NaNs of each kind, and triples made so that a result rounded to double
// falls exactly between two singles although the exact result does not.
#pragma once
#include "float/harness.hpp"

#include <cmath>
#include <vector>

namespace nue::legacy::ppc::test {

inline const std::vector<uint64_t>& edges() {
    static const std::vector<uint64_t> values = {
        0, kSign, 0x3FF0000000000000, 0xBFF0000000000000, 0x3FF8000000000000, 0x4000000000000000, 0xC008000000000000,       // 0, 1, 1.5, 2, -3
        kInfinity, kInfinity | kSign, 0x7FFA000000000000, 0xFFF4000000000000, 0x7FF8000012345678, 0xFFFFFFFFFFFFFFFF, 0x7FF0000000000001,         // NaNs: quiet, signalling, with low bits
        0x0000000000000001, 0x800FFFFFFFFFFFFF, 0x0008000000000000, 0x0010000000000000, 0x7FEFFFFFFFFFFFFF, 0xFFEFFFFFFFFFFFFF,                   // the ends of the doubles
        0x36A0000000000000, 0xB6A8000000000000, 0x3690000000000000, 0x3690000000000001, 0x380FFFFFC0000000, 0x380FFFFFE0000000,                   // denormal singles and half of the smallest
        0x3810000000000000, 0xB810000000000000, 0x380FFFFFFFFFFFFF, 0x3800000000000001,                                                           // the smallest ordinary single
        0x47EFFFFFE0000000, 0x47EFFFFFF0000000, 0x47EFFFFFEFFFFFFF, 0xC7EFFFFFE8000000, 0x47F0000000000000, 0xC7E0000000000000,                   // the largest single, and beyond
        0x3FF0000010000000, 0x3FF0000010000001, 0x3FF000000FFFFFFF, 0x3FF0000030000000, 0xBFF0000010000000, 0x3FE0000000000000,                   // halfway between singles
        0x3FF5555555555555, 0x3FF5555555555556, 0x3FF5555558000000, 0x3FF5555550000000, 0x3FFFFFFFFFFFFFFF, 0x3FEFFFFFF8000000,                   // around 25 bits
        0x4150000008000000, 0x41500000B0000000, 0x4150000010000000, 0x3E70000000000000, 0x3CB0000000000000, 0xBC90000000000000,
        0x41DFFFFFFFC00000, 0x41DFFFFFFFE00000, 0x41E0000000000000, 0xC1E0000000000000, 0xC1E0000000200000, 0xC1E00000001FFFFF,                   // the ends of the words
        0x43E0000000000000, 0xC3E0000000000000, 0x43DFFFFFFFFFFFFF, 0xC3E0000000000001, 0xBFD0000000000000, 0xBFE0000000000000};                  // and of the doublewords; -0.25, -0.5
    return values;
}
// For three operands at once.
inline const std::vector<uint64_t>& few_edges() {
    static const std::vector<uint64_t> values = {0, kSign, 0x3FF0000000000000, 0xBFF0000000000000, 0x3FF8000000000000, kInfinity, kInfinity | kSign, 0x7FFA000000000000, 0xFFF4000000000000,
        0x7FF8000012345678, 0x0000000000000001, 0x0010000000000000, 0x7FEFFFFFFFFFFFFF, 0xFFEFFFFFFFFFFFFF, 0x36A0000000000000, 0x3690000000000000, 0xB810000000000000, 0x47EFFFFFE0000000,
        0xC7F0000000000000, 0x3FF0000010000000, 0x3FF5555555555556, 0x3FF5555558000000, 0xBC90000000000000};
    return values;
}

inline uint64_t some_single() {                                         // 24 bits, between 2^-20 and 2^20
    const uint64_t r = noise();
    return (r & kSign) | (1003 + (r >> 55 & 0xFF) % 41) << 52 | (r & 0x000FFFFFE0000000ull);
}
inline uint64_t some_double() {
    const uint64_t r = noise();
    switch (r & 7) {
        case 0: return noise();                                         // anything at all
        case 1: return edges()[noise() % edges().size()];
        case 2: case 3: return some_single();
        default: return some_single() | (noise() & 0x1FFFFFFF);
    }
}

struct Operands { uint64_t a = 0, b = 0, c = 0; };

// The numbers here are made with the host's arithmetic, in its resting mode: only that the result ends up where it should matters, and the test counts how often it does.
inline Operands near_halfway(tool::Op op) {
    using tool::Op;
    const uint64_t r = noise();
    const auto bits = [](double v) { uint64_t d; std::memcpy(&d, &v, sizeof d); return d; };
    const auto number = [](uint64_t d) { double v; std::memcpy(&v, &d, sizeof v); return v; };
    const auto one_to_two = [&](uint64_t d) { return number((d & kFraction) | 0x3FF0000000000000ull); };
    const auto factor = [&] { return one_to_two(some_single()); };
    const bool low = (r & 7) == 0;                                      // where the singles are denormal
    const uint64_t k = low ? 1 + (r >> 8) % 0x7FFFFF : 0x800000 | (r >> 8 & 0x7FFFFF);
    const double middle = std::ldexp(double(2 * k + 1), low ? -150 : int(r >> 40 & 31) - 40);
    const double sign = r >> 63 ? -1 : 1, tiny = middle * std::ldexp(r >> 62 & 1 ? 1.0 : -1.0, -54 - int(r >> 46 & 31));
    const double c = factor(), part = factor() * (r >> 52 & 1 ? 0.25 : 0.75);
    Operands o;
    switch (op) {
        case Op::fadds:
        case Op::fsubs: {
            const double a = r >> 53 & 1 ? middle : middle * part * factor(), b = r >> 53 & 1 ? tiny : middle - a;
            o = {bits(sign * a), bits(op == Op::fadds ? sign * b : -sign * b), 0};
            break;
        }
        case Op::fmuls: o = {bits(sign * middle / c), 0, bits(c)}; break;
        case Op::fdivs: { const double b = one_to_two(noise()); o = {bits(sign * middle * b), bits(b), 0}; break; }
        case Op::fsqrts: o = {0, bits(middle * middle), 0}; break;
        default: {                                                      // a * c + b
            double a, b, by = c;
            if (r >> 53 & 1) {                                          // the product itself is halfway, and b is next to nothing
                uint64_t p, q;
                do { p = 4097 + (noise() % 2047) * 2; q = 4097 + (noise() % 2047) * 2; } while (p * q >= 1u << 25);
                a = std::ldexp(double(p), int(r >> 40 & 15) - 20);
                by = double(q);
                b = a * by * std::ldexp(r >> 62 & 1 ? 1.0 : -1.0, -54 - int(r >> 46 & 63));
            } else {
                a = double(float(middle * part / c));
                b = std::fma(-a, c, middle);
            }
            const bool subtract = op == Op::fmsubs || op == Op::fnmsubs;
            o = {bits(sign * a), bits(subtract ? -sign * b : sign * b), bits(by)};
        }
    }
    return o;
}

}  // namespace nue::legacy::ppc::test
