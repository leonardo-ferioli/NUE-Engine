// A processor with nothing but scalar floating point: reads a word by the tables of ARM's manual, not by the decoder under test, and calculates with float_exact.h.
#pragma once
#include "nue_legacy/arm/a64/float_exact.h"

#include <cstdint>
#include <cstdio>
#include <string>

namespace float_test {

namespace exact = nue::legacy::arm::a64_exact;

struct State {
    unsigned __int128 v[4];
    uint64_t x[2], nzcv, fpcr, fpsr;
    bool operator==(const State&) const = default;
};
inline std::string text(const State& s) {
    std::string out;
    char part[96];
    for (const unsigned __int128 v : s.v) { std::snprintf(part, sizeof part, " %016llx:%016llx", static_cast<unsigned long long>(v >> 64), static_cast<unsigned long long>(v)); out += part; }
    std::snprintf(part, sizeof part, " x %llx %llx nzcv %llx fpcr %llx fpsr %llx", static_cast<unsigned long long>(s.x[0]), static_cast<unsigned long long>(s.x[1]), static_cast<unsigned long long>(s.nzcv),
                  static_cast<unsigned long long>(s.fpcr), static_cast<unsigned long long>(s.fpsr));
    return out + part;
}

inline bool holds(uint32_t cond, uint64_t nzcv) {
    const bool n = nzcv & 8, z = nzcv & 4, c = nzcv & 2, v = nzcv & 1;
    bool r = false;
    switch (cond >> 1) {
        case 0: r = z; break;
        case 1: r = c; break;
        case 2: r = n; break;
        case 3: r = v; break;
        case 4: r = c && !z; break;
        case 5: r = n == v; break;
        case 6: r = n == v && !z; break;
        default: return true;
    }
    return r != bool(cond & 1);
}

template <class W> W arithmetic(uint32_t op, W n, W m, uint64_t fpcr, uint32_t& status) {
    switch (op) {
        case 0: return exact::mul(n, m, fpcr, status);
        case 1: return exact::div(n, m, fpcr, status);
        case 2: return exact::add(n, m, fpcr, status);
        case 3: return exact::sub(n, m, fpcr, status);
        case 4: return exact::max(n, m, fpcr, status);
        case 5: return exact::min(n, m, fpcr, status);
        case 6: return exact::maxnm(n, m, fpcr, status);
        case 7: return exact::minnm(n, m, fpcr, status);
        default: return exact::nmul(n, m, fpcr, status);
    }
}
inline exact::Rounding rounding(uint32_t field) { return exact::Rounding(field); }                       // of frint and fcvt: 0 n, 1 p, 2 m, 3 z, 4 a

template <class W> void step(uint32_t w, State& s, uint32_t& status) {
    constexpr bool wide_number = sizeof(W) == 8;
    const uint32_t d = w & 31, n = w >> 5 & 31, m = w >> 16 & 31, a = w >> 10 & 31, cond = w >> 12 & 15;
    const auto v = [&s](uint32_t r) { return W(s.v[r]); };
    if ((w & 0xFF000000) == 0x1F000000) {
        switch ((w >> 20 & 2) | (w >> 15 & 1)) {
            case 0: s.v[d] = exact::madd(v(n), v(m), v(a), s.fpcr, status); return;
            case 1: s.v[d] = exact::msub(v(n), v(m), v(a), s.fpcr, status); return;
            case 2: s.v[d] = exact::nmadd(v(n), v(m), v(a), s.fpcr, status); return;
            default: s.v[d] = exact::nmsub(v(n), v(m), v(a), s.fpcr, status); return;
        }
    }
    const bool wide = w >> 31;
    const uint32_t bits = wide ? 64 : 32, op = w >> 16 & 31;
    const bool fixed = !(w >> 21 & 1);
    if (fixed || !(w >> 10 & 63)) {                                                                        // with an integer
        const uint32_t behind = fixed ? 64 - (w >> 10 & 63) : 0, how = op >> 3;
        const uint64_t number = n == 31 ? 0 : s.x[n];
        switch (op & 7) {
            case 0: case 1: s.x[d] = exact::to_integer(v(n), behind, bits, op & 1, rounding(how), s.fpcr, status); return;
            case 2: case 3: s.v[d] = exact::from_integer<W>(number, behind, bits, op & 1, s.fpcr, status); return;
            case 4: case 5: s.x[d] = exact::to_integer(v(n), behind, bits, op & 1, exact::Away, s.fpcr, status); return;
            case 6: s.x[d] = how ? uint64_t(s.v[n] >> 64) : uint64_t(v(n)); return;
            default:
                if (how) s.v[d] = (s.v[d] & ~uint64_t(0)) | static_cast<unsigned __int128>(number) << 64;
                else s.v[d] = W(number);
                return;
        }
    }
    switch (w >> 10 & 3) {
        case 1: s.nzcv = holds(cond, s.nzcv) ? exact::compare(v(n), v(m), w >> 4 & 1, s.fpcr, status) : w & 15; return;
        case 2: s.v[d] = arithmetic(w >> 12 & 15, v(n), v(m), s.fpcr, status); return;
        case 3: s.v[d] = holds(cond, s.nzcv) ? v(n) : v(m); return;
        default: break;
    }
    if (w >> 12 & 1) {                                                                                      // VFPExpandImm: a, NOT(b), b..., cdefgh, zeros
        const uint64_t value = w >> 13 & 255, b = value >> 6 & 1;
        s.v[d] = wide_number ? W(value >> 7 << 63 | (b ? 0x3FC0000000000000 : 0x4000000000000000) | (value & 63) << 48) : W(value >> 7 << 31 | (b ? 0x3E000000 : 0x40000000) | (value & 63) << 19);
        return;
    }
    if (w >> 13 & 1) { s.nzcv = exact::compare(v(n), w & 8 ? W(0) : v(m), w >> 4 & 1, s.fpcr, status); return; }
    const uint32_t one = w >> 15 & 63;
    switch (one) {
        case 0: s.v[d] = v(n); return;
        case 1: s.v[d] = W(v(n) & ~exact::Bits<W>::kSign); return;
        case 2: s.v[d] = W(v(n) ^ exact::Bits<W>::kSign); return;
        case 3: s.v[d] = exact::sqrt(v(n), s.fpcr, status); return;
        case 4: s.v[d] = exact::convert<uint32_t>(v(n), s.fpcr, status); return;
        case 5: s.v[d] = exact::convert<uint64_t>(v(n), s.fpcr, status); return;
        case 7: s.v[d] = exact::convert<uint16_t>(v(n), s.fpcr, status); return;
        default: s.v[d] = exact::round_integral(v(n), one >= 14 ? exact::rounding_of(s.fpcr) : rounding(one - 8), one == 14, s.fpcr, status); return;
    }
}
inline void step(uint32_t w, State& s) {
    uint32_t status = 0;
    switch (w >> 22 & 3) {
        case 0: step<uint32_t>(w, s, status); break;
        case 1: case 2: step<uint64_t>(w, s, status); break;                                               // 2: fmov with the upper half
        default: {
            const uint16_t half = uint16_t(s.v[w >> 5 & 31]);
            if (w >> 15 & 1) s.v[w & 31] = exact::convert<uint64_t>(half, s.fpcr, status);
            else s.v[w & 31] = exact::convert<uint32_t>(half, s.fpcr, status);
        }
    }
    s.fpsr |= status;
}

}  // namespace float_test
