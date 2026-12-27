// The instructions on singles, as model.hpp says: exact arithmetic on integers (float/soft.hpp), rounded once to the nearest. The measured rules: the first NaN of A, B, C
// comes out quiet and with its sign, an invalid operation gives 0x7FC00000, +0 is greater than -0, and with VSCR[NJ] denormal numbers count as 0 on the way in and on
// the way out, before rounding.
#pragma once
#include "altivec/model.hpp"
#include "float/soft.hpp"
#include "isa/isa.hpp"
#include "nue_legacy/ppc/altivec/estimates.h"

#include <bit>
#include <cmath>

namespace nue::legacy::ppc::test {

// What the code under test was made with (guest.cmake).
struct FloatRules {
    bool exact = false;         // exact_single: every bit
    bool fused = true;          // fused_madd
    bool tables = true;         // exact_estimates
    bool modes = true;          // the host follows VSCR[NJ]
    bool late_flush = false;    // the host makes a result 0 that is denormal after rounding, where the console looks before it
};

inline bool nan32(uint32_t w) { return (w & 0x7FFFFFFFu) > 0x7F800000u; }
inline bool denormal32(uint32_t w) { return !(w & 0x7F800000u) && (w & 0x007FFFFFu); }
inline uint64_t widen(uint32_t w) {                                     // the double with the same value; a NaN keeps its bits
    const uint64_t sign = uint64_t(w >> 31) << 63, fraction = w & 0x007FFFFFu;
    const uint32_t exponent = w >> 23 & 0xFF;
    if (exponent == 0xFF) return sign | kInfinity | fraction << 29;
    if (exponent) return sign | uint64_t(exponent + 896) << 52 | fraction << 29;
    if (!fraction) return sign;
    const int up = std::countl_zero(uint32_t(fraction)) - 8;
    return sign | uint64_t(897 - up) << 52 | ((fraction << up & 0x007FFFFFu) << 29);
}
inline uint32_t narrow(uint64_t d) {                                    // of a double that a single holds
    const uint32_t sign = uint32_t(d >> 63) << 31, exponent = uint32_t(d >> 52 & 0x7FF), fraction = uint32_t((d & kFraction) >> 29);
    if (exponent == 0x7FF) return sign | 0x7F800000u | fraction;
    if (exponent >= 897) return sign | (exponent - 896) << 23 | fraction;
    if (exponent < 874) return sign;
    return sign | (fraction | 0x00800000u) >> (897 - exponent);
}
inline float single_of(uint32_t w) { return std::bit_cast<float>(w); }

class FloatModel {
public:
    FloatModel(Work& w, uint32_t vscr, const FloatRules& rules) : w_(w), rules_(rules), nj_(vscr >> 16 & 1), flush_(nj_ && rules.modes) {}

    bool run(tool::Op op) {
        using tool::Op;
        switch (op) {
            case Op::vaddfp: words([&](int n) { return result(n, sum(n, in(w_.a, n), in(w_.b, n), false)); }); return true;
            case Op::vsubfp: words([&](int n) { return result(n, sum(n, in(w_.a, n), in(w_.b, n), true)); }); return true;
            case Op::vmaddfp: words([&](int n) { return result(n, multiply_add(n, false)); }); return true;
            case Op::vnmsubfp: words([&](int n) { const uint64_t r = multiply_add(n, true); return result(n, is_nan(r) ? r : r ^ kSign); }); return true;
            case Op::vmaxfp: words([&](int n) { return extreme(n, true); }); return true;
            case Op::vminfp: words([&](int n) { return extreme(n, false); }); return true;
            case Op::vcmpeqfp: words([&](int n) { return compare(n) & 2 ? ~0u : 0u; }); w_.summary(); return true;
            case Op::vcmpgefp: words([&](int n) { return compare(n) & 6 ? ~0u : 0u; }); w_.summary(); return true;
            case Op::vcmpgtfp: words([&](int n) { return compare(n) & 4 ? ~0u : 0u; }); w_.summary(); return true;
            case Op::vcmpbfp: words([&](int n) { return bounds(n); }); w_.cr6 = w_.d == Bytes{} ? 2 : 0; return true;
            case Op::vrfin: words([&](int n) { return whole(n, 0); }); return true;
            case Op::vrfiz: words([&](int n) { return whole(n, 1); }); return true;
            case Op::vrfip: words([&](int n) { return whole(n, 2); }); return true;
            case Op::vrfim: words([&](int n) { return whole(n, 3); }); return true;
            case Op::vcfsx: words([&](int n) { return from_integer(w_.B<int32_t>(n)); }); return true;
            case Op::vcfux: words([&](int n) { return from_integer(w_.B<uint32_t>(n)); }); return true;
            case Op::vctsxs: words([&](int n) { return uint32_t(w_.cut<int32_t>(to_integer(n))); }); return true;
            case Op::vctuxs: words([&](int n) { return uint32_t(w_.cut<uint32_t>(to_integer(n))); }); return true;
            case Op::vrefp: case Op::vrsqrtefp: case Op::vlogefp: case Op::vexptefp: words([&](int n) { return rules_.tables ? estimate(n, op) : plain(n, op); }); return true;
            default: return false;
        }
    }

private:
    template <class F> void words(F f) { for (int n = 0; n < 4; ++n) set_element<uint32_t>(w_.d, n, f(n)); }
    uint32_t flushed(uint32_t v) const { return flush_ && denormal32(v) ? v & 0x80000000u : v; }
    uint64_t in(const Bytes& from, int n) const { return widen(flushed(element<uint32_t>(from, n))); }
    Soft soft() const { Soft s; s.single = true; s.flush = flush_; return s; }

    // A word of the result, and what may differ from it: the host picks its NaN, and looks after rounding whether to flush.
    uint32_t result(int n, uint64_t d) {
        if (!rules_.exact && is_nan(d)) w_.match[n] = Match::AnyNaN;
        return narrow(d);
    }
    void edge(int n, const Soft& s) { if (s.edge && rules_.late_flush && !rules_.exact) w_.match[n] = Match::SmallestOrZero; }

    uint64_t sum(int, uint64_t a, uint64_t b, bool subtract) {
        Soft s = soft();
        return s.add(a, subtract && !is_nan(b) ? b ^ kSign : b);
    }
    uint64_t multiply_add(int n, bool subtract) {                       // a * c + b, a * c - b; the operands of vmaddfp are vD, vA, vC, vB
        const uint64_t a = in(w_.a, n), b = in(w_.b, n), c = in(w_.c, n);
        Soft s = soft();
        uint64_t r;
        if (rules_.fused || rules_.exact) r = s.multiply_add(a, c, b, subtract);
        else if (is_nan(a) || is_nan(b) || is_nan(c)) r = s.nan({a, b, c});
        else {
            const uint64_t p = s.multiply(a, c);
            r = is_nan(p) ? p : s.add(p, subtract ? b ^ kSign : b);
        }
        edge(n, s);
        return r;
    }
    uint32_t extreme(int n, bool greater) const {
        const uint32_t a = flushed(element<uint32_t>(w_.a, n)), b = flushed(element<uint32_t>(w_.b, n));
        if (nan32(a) || nan32(b)) return (nan32(a) ? a : b) | 0x00400000u;
        const auto place = [](uint32_t v) { return v >> 31 ? -int64_t(v & 0x7FFFFFFFu) - 1 : int64_t(v); };                  // -0 comes before +0
        return (place(a) > place(b)) == greater ? a : b;
    }
    uint32_t compare(int n) const { return soft_compare(in(w_.a, n), in(w_.b, n)); }                          // 8 less, 4 greater, 2 equal, 1 unordered
    uint32_t bounds(int n) const {
        const uint64_t a = in(w_.a, n), b = in(w_.b, n);
        const bool above = !(soft_compare(a, b) & 10), below = !(soft_compare(a, is_nan(b) ? b : b ^ kSign) & 6);
        return (above ? 0x80000000u : 0u) | (below ? 0x40000000u : 0u);
    }
    uint32_t whole(int n, int mode) const {                             // Soft's modes: nearest, to zero, up, down
        const uint32_t b = flushed(element<uint32_t>(w_.b, n)), sign = b & 0x80000000u;
        if (nan32(b)) return b | 0x00400000u;
        if ((b & 0x7FFFFFFFu) >= 0x4B000000u) return b;                 // 2^23 and more have nothing behind the point
        const int64_t v = soft_integer(widen(b), 64, mode);
        return v == 0 ? sign : narrow(soft_from_integer(v, 0));
    }
    uint32_t from_integer(int64_t v) const {
        if (v == 0) return 0;
        Soft s;
        s.single = true;
        return narrow(s.round(Exact{v < 0, -w_.number, Big::of(uint64_t(v < 0 ? -v : v))}));
    }
    int64_t to_integer(int n) const {                                   // with number bits behind the point, cut; far outside when it is beyond any word
        const uint32_t b = element<uint32_t>(w_.b, n);
        if (nan32(b)) return 0;
        const int exponent = int(b >> 23 & 0xFF) - 150 + w_.number;
        const int64_t m = (b & 0x007FFFFFu) | 0x00800000u;
        const int64_t v = !(b & 0x7F800000u) ? 0 : exponent >= 16 || !(~b & 0x7F800000u) ? int64_t(1) << 40 : exponent >= 0 ? m << exponent : exponent > -40 ? m >> -exponent : 0;
        return b >> 31 ? -v : v;
    }
    // The estimates: the scalar form of the header, which estimates.cpp holds against recorded results. What is compared here are the lanes.
    uint32_t estimate(int n, tool::Op op) const {
        const uint32_t b = element<uint32_t>(w_.b, n);
        using tool::Op;
        return op == Op::vrefp ? ppc_vrefp_of(b, nj_) : op == Op::vrsqrtefp ? ppc_vrsqrtefp_of(b, nj_) : op == Op::vlogefp ? ppc_vlogefp_of(b, nj_) : ppc_vexptefp_of(b, nj_);
    }
    uint32_t plain(int n, tool::Op op) {
        using tool::Op;
        const uint32_t b = flushed(element<uint32_t>(w_.b, n));
        if (op == Op::vlogefp || op == Op::vexptefp) {                  // the library's, to a few units of the last place
            w_.match[n] = nan32(b) || (op == Op::vlogefp && b > 0x80000000u) ? Match::AnyNaN : Match::Near;
            return std::bit_cast<uint32_t>(op == Op::vlogefp ? std::log2(single_of(b)) : std::exp2(single_of(b)));
        }
        Soft s = soft();
        uint64_t x = widen(b);
        if (op == Op::vrsqrtefp) x = s.root(x);
        const uint64_t r = s.divide(0x3FF0000000000000ull, x);
        edge(n, s);
        return result(n, r);
    }

    Work& w_;
    const FloatRules& rules_;
    bool nj_, flush_;
};

}  // namespace nue::legacy::ppc::test
