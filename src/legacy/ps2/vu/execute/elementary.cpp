// The elementary functions of unit 1, whose results go to P. The unit has a multiplier and an adder like the others and a divider like the one behind Q, and works through these formulas with them, so each step is cut off
// as everywhere on this processor (mips/ops/ee_float.hpp): too large is the largest number, zero divided by zero is the largest number too, and there is no other special case. EATAN of -1, for example, divides by zero
// and gives the sum of the series for the largest number.
//
// The constants are those of the unit's series, as Play! has them (Source/ee/MA_VU_Lower.cpp of https://github.com/jpd002/Play-, commit fcca0c4ad8dc6cbc4f182194a067247a9c564f7c, BSD-2-Clause, copyright (c) 2006-2026
// Jean-Philip Desjardins: licenses/jpd002__Play-.txt). In which order the unit multiplies and adds was found by trying: these orders give all 208 results that a console recorded in ps2autotests
// (tests/vu/lower/efu.expected). It shows in the last places: a * b is not always b * a, and the constant term is added before the last one, not at an end.
#include "nue_legacy/ps2/vu/operations.hpp"

namespace nue::legacy::ps2::vu {

namespace {

constexpr uint32_t kOne = numbers::kOne;

uint32_t sum(uint32_t a, uint32_t b) { return numbers::add(a, b).bits; }
uint32_t product(uint32_t a, uint32_t b) { return numbers::mul(a, b).bits; }
uint32_t quotient(uint32_t a, uint32_t b) { return numbers::div(a, b).bits; }
uint32_t root(uint32_t v) { return numbers::sqrt(v).bits; }

uint32_t length_squared(const Vec4& v) { return sum(sum(product(v.u32[0], v.u32[0]), product(v.u32[1], v.u32[1])), product(v.u32[2], v.u32[2])); }

// pi / 4 + the series of the arcus tangent, for (x - 1) / (x + 1) or (y - x) / (y + x)
uint32_t arcus_tangent(uint32_t t) {
    static constexpr uint32_t factors[8] = {0x3F7FFFF5, 0xBEAAA61C, 0x3E4C40A6, 0xBE0E6C63, 0x3DC577DF, 0xBD6501C4, 0x3CB31652, 0xBB84D7E7};          // of t, t^3 .. t^15
    constexpr uint32_t quarter_pi = 0x3F490FDB;
    const uint32_t square = product(t, t);
    uint32_t power = t, result = product(factors[0], t);
    for (unsigned n = 1; n < 8; ++n) {
        if (n == 7) result = sum(result, product(kOne, quarter_pi));
        power = product(power, square);
        result = sum(result, product(power, factors[n]));
    }
    return result;
}

}  // namespace

uint32_t esadd(const Vec4& v) { return length_squared(v); }
uint32_t ersadd(const Vec4& v) { return quotient(kOne, length_squared(v)); }
uint32_t eleng(const Vec4& v) { return root(length_squared(v)); }
uint32_t erleng(const Vec4& v) { return quotient(kOne, root(length_squared(v))); }
uint32_t esum(const Vec4& v) { return sum(sum(sum(v.u32[0], v.u32[1]), v.u32[2]), v.u32[3]); }
uint32_t esqrt(uint32_t x) { return root(x); }
uint32_t ersqrt(uint32_t x) { return quotient(kOne, root(x)); }
uint32_t ercpr(uint32_t x) { return quotient(kOne, x); }

uint32_t eatan(uint32_t x) { return arcus_tangent(quotient(numbers::sub(x, kOne).bits, sum(x, kOne))); }
uint32_t eatanxy(const Vec4& v) { return arcus_tangent(quotient(numbers::sub(v.u32[1], v.u32[0]).bits, sum(v.u32[1], v.u32[0]))); }
uint32_t eatanxz(const Vec4& v) { return arcus_tangent(quotient(numbers::sub(v.u32[2], v.u32[0]).bits, sum(v.u32[2], v.u32[0]))); }

uint32_t esin(uint32_t x) {
    static constexpr uint32_t factors[4] = {0xBE2AAAA4, 0x3C08873E, 0xB94FB21F, 0x362E9C14};                                                       // of x^3, x^5, x^7, x^9
    const uint32_t square = product(x, x);
    uint32_t power = x, result = product(x, kOne);
    for (const uint32_t factor : factors) {
        power = product(power, square);
        result = sum(result, product(power, factor));
    }
    return result;
}

// 1 / (1 + the series)^4
uint32_t eexp(uint32_t x) {
    static constexpr uint32_t factors[6] = {0x3E7FFFA8, 0x3D0007F4, 0x3B29D3FF, 0x3933E553, 0x36B63510, 0x353961AC};                                // of x .. x^6
    uint32_t power = x, result = product(factors[0], x);
    for (unsigned n = 1; n < 6; ++n) {
        if (n == 5) result = sum(result, kOne);
        power = product(power, x);
        result = sum(result, product(power, factors[n]));
    }
    result = product(result, result);
    return quotient(kOne, product(result, result));
}

uint32_t elementary(const Instruction& i, const VuRegisters& r) {
    const Vec4& v = r.vf[i.ls];
    const uint32_t x = v.u32[i.fsf];
    switch (i.lower) {
    case Lower::esadd: return esadd(v);
    case Lower::ersadd: return ersadd(v);
    case Lower::eleng: return eleng(v);
    case Lower::erleng: return erleng(v);
    case Lower::esum: return esum(v);
    case Lower::eatanxy: return eatanxy(v);
    case Lower::eatanxz: return eatanxz(v);
    case Lower::esqrt: return esqrt(x);
    case Lower::ersqrt: return ersqrt(x);
    case Lower::ercpr: return ercpr(x);
    case Lower::esin: return esin(x);
    case Lower::eatan: return eatan(x);
    case Lower::eexp: return eexp(x);
    default: return r.p.u32;
    }
}

}  // namespace nue::legacy::ps2::vu
