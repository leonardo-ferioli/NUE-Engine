// The PSP's vector unit once more, for the tests: written from the same rules as ops/vfpu_*.hpp in another way. Registers are numbers in a list, prefixes are taken apart into four fields a lane instead of being rewritten
// as words, sums and products go through double precision instead of single, the dot product through floor() instead of shifts. What a mistake in the masks, the order of the lanes or the rounding of one of the two would
// give, the other does not.
//
// The functions of a single number (reciprocals, sines, ...) are taken from ops/vfpu_functions.hpp: test_vfpu_ops looks at those themselves, against the mathematics.
#pragma once

#include "nue_legacy/mips/ops/vfpu_functions.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>

namespace vfpu_reference {

using Vector = std::array<uint32_t, 4>;

inline constexpr uint32_t kSign = 0x80000000, kInfinity = 0x7F800000, kOwnNan = 0x7F800001;
inline constexpr double kSmallest = 0x1p-126, kRoundsUpToIt = 0x1.FFFFFFp-127;          // the smallest normal number; what is not below the second one rounds up to it with 24 bits

inline float real(uint32_t b) { float v; std::memcpy(&v, &b, sizeof v); return v; }
inline uint32_t raw(float v) { uint32_t b; std::memcpy(&b, &v, sizeof b); return b; }
inline bool nan(uint32_t b) { return std::isnan(real(b)); }
inline bool infinite(uint32_t b) { return std::isinf(real(b)); }
inline bool tiny(uint32_t b) { return std::fabs(real(b)) < 0x1p-126f; }                 // counts as 0

// Where number i of a register of n numbers is: v[matrix * 16 + column * 4 + row].
inline unsigned place(unsigned reg, unsigned n, unsigned i) {
    const unsigned matrix = reg / 4 % 8, low = reg % 4, high = reg / 32 % 4;
    if (n == 1) return matrix * 16 + low * 4 + high;
    const bool row = high % 2 == 1;
    const unsigned from = high / 2 * (n == 3 ? 1 : 2), along = (from + i) % 4;
    return row ? matrix * 16 + along * 4 + low : matrix * 16 + low * 4 + along;
}

// ---- numbers
inline uint32_t sum(uint32_t a, uint32_t b) {
    if (nan(a)) return (a & kSign) | kOwnNan;
    if (nan(b)) return (b & kSign) | kOwnNan;
    const double exact = double(tiny(a) ? std::copysign(0.0f, real(a)) : real(a)) + double(tiny(b) ? std::copysign(0.0f, real(b)) : real(b));
    if (std::isnan(exact)) return kOwnNan;
    const float r = float(exact);                                                       // rounding twice does no harm: double has more than twice the digits
    return std::fabs(r) < 0x1p-126f ? raw(std::copysign(0.0f, r)) : raw(r);
}
inline uint32_t negated(uint32_t a) { return a ^ kSign; }
inline uint32_t difference(uint32_t a, uint32_t b) { return nan(b) ? sum(a, b) : sum(a, negated(b)); }
inline uint32_t rounded(uint32_t sign, double magnitude) {
    if (magnitude < kRoundsUpToIt) return sign;
    if (magnitude < kSmallest) return sign | 0x00800000;
    return sign | raw(float(magnitude));
}
inline uint32_t product(uint32_t a, uint32_t b) {
    const uint32_t sign = (a ^ b) & kSign;
    if (nan(a) || nan(b) || (infinite(a) && tiny(b)) || (tiny(a) && infinite(b))) return sign | kOwnNan;
    if (infinite(a) || infinite(b)) return sign | kInfinity;
    if (tiny(a) || tiny(b)) return sign;
    return rounded(sign, std::fabs(double(real(a)) * double(real(b))));
}
inline uint32_t quotient(uint32_t a, uint32_t b) {
    const uint32_t sign = (a ^ b) & kSign;
    if (nan(a) || nan(b) || (infinite(a) && infinite(b)) || (tiny(a) && tiny(b))) return sign | kOwnNan;
    if (infinite(a) || tiny(b)) return sign | kInfinity;
    if (infinite(b) || tiny(a)) return sign;
    return rounded(sign, std::fabs(double(real(a)) / double(real(b))));
}
inline int64_t rank(uint32_t b) { return tiny(b) ? 0 : b & kSign ? -int64_t(b & 0x7FFFFFFF) : int64_t(b); }

inline uint32_t dot(const Vector& a, const Vector& b) {
    bool up = false, down = false;
    int top = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (nan(a[i]) || nan(b[i]) || (infinite(a[i]) && tiny(b[i])) || (tiny(a[i]) && infinite(b[i]))) return kOwnNan;
        if (infinite(a[i]) || infinite(b[i])) (((a[i] ^ b[i]) & kSign) ? down : up) = true;
        else if (!tiny(a[i]) && !tiny(b[i])) top = std::max(top, std::ilogb(real(a[i])) + std::ilogb(real(b[i])) + 1000);
    }
    if (up && down) return kOwnNan;
    if (up || down) return (down ? kSign : 0) | kInfinity;
    double total = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (tiny(a[i]) || tiny(b[i])) continue;
        const int e = std::ilogb(real(a[i])) + std::ilogb(real(b[i]));
        const double exact = std::ldexp(std::fabs(double(real(a[i])) * double(real(b[i]))), 25 - e);             // 1 to 4 times 2^25
        double term = std::floor(exact);
        if (term != exact && std::fmod(term, 2) == 0) term += 1;                                                    // the last digit tells that something is missing
        term = std::floor(std::ldexp(term, e + 1000 - top));
        total += ((a[i] ^ b[i]) & kSign) ? -term : term;
    }
    return rounded(total < 0 ? kSign : 0, std::ldexp(std::floor(std::fabs(total) / 4), top - 1000 - 23));
}

inline uint32_t clamped(uint32_t b, float low) {                                        // to low .. 1
    if (nan(b)) return b;
    return real(b) <= low ? raw(low) : real(b) > 1 ? raw(1.0f) : b;
}

// ---- prefixes
struct Terms {
    unsigned lane[4];
    bool absolute[4], constant[4], negative[4];
    explicit Terms(uint32_t word) {
        for (unsigned i = 0; i < 4; ++i) {
            lane[i] = word / (1u << 2 * i) % 4;
            absolute[i] = word / (0x100u << i) % 2 != 0;
            constant[i] = word / (0x1000u << i) % 2 != 0;
            negative[i] = word / (0x10000u << i) % 2 != 0;
        }
    }
    Terms& lanes(std::array<unsigned, 4> to, unsigned count = 4) { for (unsigned i = 0; i < count; ++i) lane[i] = to[i]; return *this; }
    // A constant instead of whatever lane was asked for: 0 for 0, 1 for 1. The bit for "absolute" still makes it 3 or 1/3.
    Terms& constants(std::array<unsigned, 4> to) { for (unsigned i = 0; i < 4; ++i) { constant[i] = true; lane[i] = to[i]; } return *this; }
    Terms& negate(std::array<bool, 4> which) { for (unsigned i = 0; i < 4; ++i) negative[i] = negative[i] || which[i]; return *this; }
    Terms& only_negate(std::array<bool, 4> which) { for (unsigned i = 0; i < 4; ++i) negative[i] = which[i]; return *this; }
    Terms& positive() { for (bool& n : negative) n = false; return *this; }
};
// Lane i of an operand that has `have` lanes. A lane that it does not have is 0, and `missing` is told.
inline uint32_t pick(const Vector& v, unsigned have, const Terms& p, unsigned i, bool* missing = nullptr) {
    static constexpr float values[8] = {0, 1, 2, 0.5f, 3, 1.0f / 3, 0.25f, 1.0f / 6};
    uint32_t b = 0;
    if (p.constant[i]) b = raw(values[p.lane[i] + (p.absolute[i] ? 4 : 0)]);
    else if (p.lane[i] < have) b = p.absolute[i] ? v[p.lane[i]] & ~kSign : v[p.lane[i]];
    else if (missing) *missing = true;
    return p.negative[i] ? negated(b) : b;
}
inline Vector pick_all(const Vector& v, unsigned have, const Terms& p) { Vector out = {}; for (unsigned i = 0; i < 4; ++i) out[i] = pick(v, have, p, i); return out; }

// ---- the unit
class Unit {
public:
    uint32_t v[128] = {};
    uint32_t conditions = 0x3F;
    uint32_t s = 0xE4, t = 0xE4, d = 0;                                                  // the prefixes for the next instruction

    // One of the forms of vfpu_forms.hpp. `extra` is what else is in its word.
    void run(const std::string& op, unsigned n, int extra, unsigned vd, unsigned vs, unsigned vt) {
        calculate(op, n, extra, vd, vs, vt);
        s = t = 0xE4;
        d = 0;
    }

private:
    Vector read(unsigned reg, unsigned n) const { Vector out = {}; for (unsigned i = 0; i < n; ++i) out[i] = v[place(reg, n, i)]; return out; }
    // `how`: which lane of the d prefix is for lane i
    void write_lane(unsigned reg, unsigned n, unsigned i, uint32_t value, unsigned how, bool clamps) {
        const unsigned code = d >> 2 * how & 3;
        if (clamps && code == 1) value = clamped(value, 0);
        if (clamps && code == 3) value = clamped(value, -1);
        if (!(d >> (8 + how) & 1)) v[place(reg, n, i)] = value;
    }
    void write(unsigned reg, unsigned n, const Vector& r, bool clamps = true) { for (unsigned i = 0; i < n; ++i) write_lane(reg, n, i, r[i], i, clamps); }
    void write_last(unsigned reg, unsigned n, const Vector& r) {                         // only the last lane hears the prefix, and what it says for the first one
        for (unsigned i = 0; i + 1 < n; ++i) v[place(reg, n, i)] = r[i];
        write_lane(reg, n, n - 1, r[n - 1], 0, true);
    }
    static unsigned vector(unsigned matrix, unsigned k) { return matrix / 4 * 4 + (matrix + k) % 4; }

    static uint32_t function(const std::string& op, uint32_t b) {
        namespace own = nue::legacy::mips::ops::vfpu;
        if (op == "vrcp") return own::rcp_bits(b);
        if (op == "vrsq") return own::rsq_bits(b);
        if (op == "vsqrt") return own::sqrt_bits(b);
        if (op == "vsin") return own::sin_bits(b);
        if (op == "vcos") return own::cos_bits(b);
        if (op == "vasin") return own::asin_bits(b);
        if (op == "vexp2") return own::exp2_bits(b);
        if (op == "vlog2") return own::log2_bits(b);
        if (op == "vnrcp") return negated(own::rcp_bits(b));
        if (op == "vnsin") return negated(own::sin_bits(b));
        return own::exp2_bits(negated(b));                                              // vrexp2
    }

    static uint32_t half_to_single(uint32_t h) {
        const int e = int(h >> 10 & 31);
        const uint32_t sign = h & 0x8000 ? kSign : 0, m = h & 1023;
        return e == 0 ? sign : e == 31 ? sign | kInfinity | m : sign | raw(std::ldexp(1.0f + float(m) / 1024, e - 15));
    }
    static uint32_t single_to_half(uint32_t b) {
        const uint32_t sign = b & kSign ? 0x8000 : 0;
        const float x = std::fabs(real(b));
        if (nan(b)) return sign | 0x7C00 | (b & 1023);
        if (x < 0x1p-14f) return sign;
        if (x >= 65536) return sign | 0x7C00;
        const int e = std::ilogb(x);
        return sign | uint32_t(e + 15) << 10 | uint32_t(std::floor((std::ldexp(x, -e) - 1) * 1024));
    }
    static uint32_t to_whole(uint32_t b, int scale, unsigned mode) {
        if (nan(b)) return 0x7FFFFFFF;
        const double x = std::ldexp(double(real(b)), scale);
        const double r = mode == 0 ? std::nearbyint(x) : mode == 1 ? std::trunc(x) : mode == 2 ? std::ceil(x) : std::floor(x);
        return r >= 2147483647.0 ? 0x7FFFFFFF : r <= -2147483648.0 ? 0x80000000 : uint32_t(int32_t(r));
    }

    void calculate(const std::string& op, unsigned n, int extra, unsigned vd, unsigned vs, unsigned vt) {
        const Terms ps(s), pt(t);
        const auto is = [&](std::initializer_list<const char*> names) { for (const char* name : names) if (op == name) return true; return false; };
        const uint32_t one = raw(1.0f), minus_one = raw(-1.0f);
        Vector r = {};

        if (is({"vadd", "vsub", "vmul", "vmin", "vmax", "vscmp", "vsge", "vslt"})) {
            const Vector a = read(vs, n), b = read(vt, n);
            for (unsigned i = 0; i < n; ++i) {
                bool missing = false;
                const uint32_t x = pick(a, n, ps, i, &missing), y = pick(b, n, pt, i, &missing);
                const bool numbers = !nan(x) && !nan(y);
                if (op == "vadd") r[i] = sum(x, y);
                if (op == "vsub") r[i] = difference(x, y);
                if (op == "vmul") r[i] = product(x, y);
                if (op == "vmin") r[i] = rank(x) < rank(y) ? x : y;
                if (op == "vmax") r[i] = rank(x) > rank(y) ? x : y;
                if (op == "vscmp") {
                    const int64_t p = x & kSign ? -int64_t(x & 0x7FFFFFFF) : int64_t(x), q = y & kSign ? -int64_t(y & 0x7FFFFFFF) : int64_t(y);
                    r[i] = p > q ? one : p < q ? minus_one : 0;
                }
                if (op == "vsge") r[i] = numbers && real(x) >= real(y) ? one : 0;
                if (op == "vslt") r[i] = numbers && real(x) < real(y) ? one : 0;
                if (missing) r[i] = 0;
            }
            return write(vd, n, r, !is({"vsge", "vslt"}));
        }
        if (is({"vdiv", "vrcp", "vrsq", "vsqrt", "vsin", "vcos", "vasin", "vexp2", "vlog2", "vnrcp", "vnsin", "vrexp2"})) {
            const Vector a = read(vs, n), b = read(vt, n);
            for (unsigned i = 0; i < n; ++i) {
                uint32_t x = a[i], y = b[i];
                bool missing = false;
                if (i == n - 1) {
                    Terms first = ps;
                    if (is({"vnrcp", "vnsin", "vrexp2"})) first.negative[0] = false;
                    x = pick({x}, 1, first, 0, &missing);
                    if (op == "vdiv") y = pick({y}, 1, pt, 0, &missing);
                }
                r[i] = missing ? 0 : op == "vdiv" ? quotient(x, y) : function(op, x);
            }
            return write_last(vd, n, r);
        }
        if (is({"vmov", "vabs", "vneg", "vsat0", "vsat1", "vf2in", "vf2iz", "vf2iu", "vf2id", "vi2f", "vocp", "vsgn"})) {
            const Vector a = read(vs, n);
            Terms p = ps;
            if (op == "vabs") for (bool& x : p.absolute) x = true;
            if (is({"vneg", "vocp"})) p.negate({true, true, true, true});
            for (unsigned i = 0; i < n; ++i) {
                bool missing = false;
                const uint32_t x = pick(a, n, p, i, &missing);
                if (is({"vmov", "vabs", "vneg"})) r[i] = x;
                if (op == "vsat0") r[i] = clamped(x, 0);
                if (op == "vsat1") r[i] = clamped(x, -1);
                if (op == "vf2in") r[i] = to_whole(x, extra, 0);
                if (op == "vf2iz") r[i] = to_whole(x, extra, 1);
                if (op == "vf2iu") r[i] = to_whole(x, extra, 2);
                if (op == "vf2id") r[i] = to_whole(x, extra, 3);
                if (op == "vi2f") r[i] = raw(std::ldexp(float(double(int32_t(x))), -extra));
                if (op == "vocp") {
                    if (Terms(t).lane[i] >= n && !Terms(t).constant[i]) missing = true;
                    r[i] = missing ? 0 : nan(x) ? x & ~kSign : sum(pick({}, 4, Terms(t).constants({1, 1, 1, 1}), i), x);
                }
                if (op == "vsgn") {
                    const uint32_t y = difference(x, pick({}, 4, Terms(t).constants({0, 0, 0, 0}), i));
                    r[i] = missing || real(y) == 0 ? 0 : y & kSign ? minus_one : one;
                }
            }
            return write(vd, n, r, !is({"vsat1", "vf2in", "vf2iz", "vf2iu", "vf2id"}));
        }
        if (op == "vsocp") {
            const Vector a = read(vs, n);
            const Vector x = pick_all(a, 2 * n, Terms(s).lanes({0, 0, 1, 1}).only_negate({true, false, true, false})), c = pick_all({}, 4, Terms(t).constants({1, 0, 1, 0}));
            for (unsigned i = 0; i < 2 * n; ++i) r[i] = clamped(sum(c[i], x[i]), 0);
            return write(vd, 2 * n, r, false);
        }
        if (is({"vbfy1", "vbfy2"})) {
            const Vector a = read(vs, n);
            const bool first = op == "vbfy1";
            const Terms p = Terms(s).negate(first ? std::array<bool, 4>{false, true, false, true} : std::array<bool, 4>{false, false, true, true});
            const Terms q = Terms(t).lanes(first ? std::array<unsigned, 4>{1, 0, 3, 2} : std::array<unsigned, 4>{2, 3, 0, 1});
            for (unsigned i = 0; i < n; ++i) r[i] = sum(pick(a, n, p, i), pick(a, n, q, i));
            return write(vd, n, r);
        }
        if (is({"vsrt1", "vsrt2", "vsrt3", "vsrt4"})) {
            const Vector a = read(vs, 4);
            const bool pairs = is({"vsrt1", "vsrt3"}), rising = is({"vsrt1", "vsrt2"});
            const Vector x = pick_all(a, 4, ps), y = pick_all(a, 4, Terms(t).lanes(pairs ? std::array<unsigned, 4>{1, 0, 3, 2} : std::array<unsigned, 4>{3, 2, 1, 0}));
            for (unsigned i = 0; i < 4; ++i) {
                const bool begin = pairs ? i % 2 == 0 : i < 2;
                if (begin == rising) r[i] = rank(y[i]) < rank(x[i]) ? y[i] : x[i];                            // the smaller one, its own when they are equal
                else r[i] = rank(x[i]) > rank(y[i]) ? x[i] : y[i];
            }
            return write(vd, 4, r);
        }

        // ---- sums of products: four lanes always
        const Vector a = read(vs, n);
        if (is({"vdot", "vhdp", "vdet", "vfad", "vavg"})) {
            const Vector b = read(vt, n);
            Terms p = ps, q = pt;
            if (op == "vhdp") { p.constant[n - 1] = true; p.lane[n - 1] = 1; }
            if (op == "vdet") q.lanes({1, 0}, 2);
            if (op == "vfad") q.constants({1, 1, 1, 1});
            if (op == "vavg") {
                const unsigned lane = n == 2 ? 3 : n == 3 ? 1 : 2;                                                  // 1/2, 1/3, 1/4 in the two lists of constants
                q.constants({lane, lane, lane, lane});
                for (bool& x : q.absolute) x = n != 2;
            }
            Vector x = pick_all(a, 4, p);
            if (op == "vdet") x[1] = negated(x[1]);
            return write(vd, 1, {dot(x, pick_all(is({"vfad", "vavg"}) ? Vector{} : b, 4, q))});
        }
        if (is({"vcrsp", "vqmul"})) {
            const Vector b = read(vt, n);
            const auto m = [](uint32_t x) { return negated(x); };
            if (op == "vcrsp") {
                r[0] = dot(a, {0, b[2], m(b[1]), 0});
                r[1] = dot(a, {m(b[2]), 0, b[0], 0});
                r[2] = dot(pick_all(a, 4, ps), pick_all(b, 4, Terms(t).lanes({1, 0, 3, 2}).only_negate({false, true, false, false})));
            } else {
                r[0] = dot(a, {b[3], b[2], m(b[1]), b[0]});
                r[1] = dot(a, {m(b[2]), b[3], b[0], b[1]});
                r[2] = dot(a, {b[1], m(b[0]), b[3], b[2]});
                r[3] = dot(pick_all(a, 4, ps), pick_all(b, 4, Terms(t).lanes({0, 1, 2, 3}).only_negate({true, true, true, false})));
            }
            return write_last(vd, n, r);
        }
        if (is({"vscl", "vcrs"})) {
            const Vector b = read(vt, op == "vscl" ? 1 : 3);
            const unsigned row = vt / 32;
            Vector whole = {};
            whole[row] = b[0];
            for (unsigned i = 0; i < n; ++i) {
                if (op == "vscl") r[i] = product(pick(a, n, ps, i), pick(whole, 4, Terms(t).lanes({row, row, row, row}), i));
                else r[i] = product(pick(a, 3, Terms(s).lanes({1, 2, 0}, 3), i), pick(b, 3, Terms(t).lanes({2, 0, 1}, 3), i));
            }
            return write(vd, n, r);
        }

        // ---- constants
        if (is({"vzero", "vone", "vidt", "vcst", "viim", "vfim"})) {
            std::array<unsigned, 4> c = {};
            for (unsigned i = 0; i < 4; ++i) c[i] = op == "vone" || (op == "vidt" && i == vd % n) ? 1 : 0;
            r = pick_all({}, 4, Terms(s).constants(c));
            if (op == "vcst") r.fill(extra < 20 ? nue::legacy::mips::ops::vfpu::kTable[extra] : 0);
            if (op == "viim") r[0] = raw(float(extra));
            if (op == "vfim") r[0] = half_to_single(uint32_t(extra));
            return write(vd, n, r);
        }

        // ---- conversions that change the number of lanes
        const Vector x = pick_all(a, n, ps), all = pick_all(a, 4, ps);
        if (op == "vh2f") { for (unsigned i = 0; i < 2 * n; ++i) r[i] = half_to_single(i % 2 ? x[i / 2] / 65536 : x[i / 2] % 65536); return write(vd, 2 * n, r); }
        if (op == "vf2h") { for (unsigned i = 0; i < n; ++i) r[i / 2] += single_to_half(all[i]) * (i % 2 ? 65536 : 1); return write(vd, n / 2, r); }
        if (op == "vuc2ifs") { for (unsigned i = 0; i < 4; ++i) r[i] = uint32_t(uint64_t(x[0] >> 8 * i & 255) * 0xFFFFFFFF / 255 / 2); return write(vd, 4, r); }
        if (op == "vc2i") { for (unsigned i = 0; i < 4; ++i) r[i] = (x[0] >> 8 * i & 255) * 0x1000000; return write(vd, 4, r); }
        if (is({"vus2i", "vs2i"})) { for (unsigned i = 0; i < 2 * n; ++i) r[i] = (x[i / 2] >> (i % 2 ? 16 : 0) & 65535) * (op == "vs2i" ? 65536 : 32768); return write(vd, 2 * n, r); }
        if (is({"vi2uc", "vi2c"})) {
            for (unsigned i = 0; i < 4; ++i) r[0] += (op == "vi2c" ? all[i] / 0x1000000 : int32_t(all[i]) < 0 ? 0 : all[i] / 0x800000) << 8 * i;
            return write(vd, 1, r);
        }
        if (is({"vi2us", "vi2s"})) {
            for (unsigned i = 0; i < n; ++i) r[i / 2] += (op == "vi2s" ? all[i] / 65536 : int32_t(all[i]) < 0 ? 0 : all[i] / 32768) << (i % 2 ? 16 : 0);
            return write(vd, n / 2, r);
        }
        if (is({"vt4444", "vt5551", "vt5650"})) {
            const unsigned width[3][4] = {{4, 4, 4, 4}, {5, 5, 5, 1}, {5, 6, 5, 0}};
            for (unsigned i = 0; i < 4; ++i) {
                uint32_t colour = 0, at = 0;
                for (unsigned part = 0; part < 4; ++part) {
                    const unsigned bits = width[op == "vt4444" ? 0 : op == "vt5551" ? 1 : 2][part];
                    colour += (all[i] >> 8 * part & 255) / (1u << (8 - bits)) << at;
                    at += bits;
                }
                r[i / 2] += colour << (i % 2 ? 16 : 0);
            }
            return write(vd, 2, r);
        }

        // ---- the parts of a number
        if (is({"vlgb", "vsbz", "vsbn", "vwbn"})) {
            bool missing = false;
            const uint32_t b = pick(a, 1, ps, 0, &missing), field = b / 0x800000 % 256;
            if (op == "vlgb") r[0] = field == 255 ? b : field == 0 ? kSign | kInfinity : raw(float(int(field) - 127));
            if (op == "vsbz") r[0] = nan(b) || field == 0 ? b : raw(1.0f + float(b % 0x800000) / 0x800000);
            if (op == "vsbn") r[0] = field == 0 || field == 255 ? b : (b & 0x807FFFFF) + (127 + pick(read(vt, 1), 1, pt, 0)) % 256 * 0x800000;
            if (op == "vwbn") {
                const uint32_t wanted = uint32_t(extra), significand = b % 0x800000 + 0x800000;
                const uint32_t moved = wanted > field ? significand / (1u << (wanted - field) % 16) : uint32_t(uint64_t(significand) * (1u << (field - wanted) % 16) % 0x100000000);
                r[0] = field == 0 || field == 255 ? b | wanted * 0x800000 : (b & kSign) + wanted * 0x800000 + moved % 0x800000;
            }
            if (missing && is({"vlgb", "vwbn"})) r[0] = 0;
            return write(vd, 1, r);
        }

        // ---- conditions
        if (op == "vcmp") {
            const Vector y = pick_all(read(vt, n), n, pt);
            unsigned set = 0;
            for (unsigned i = 0; i < n; ++i) {
                const float f = real(x[i]), g = real(y[i]);
                const bool answers[16] = {false, f == g, f < g, f <= g, true, f != g, f >= g, f > g, f == 0, std::isnan(f), std::isinf(f), !std::isfinite(f), f != 0, !std::isnan(f), !std::isinf(f), std::isfinite(f)};
                if (answers[extra]) { ++set; conditions |= 1u << i; } else conditions &= ~(1u << i);
            }
            conditions = (conditions & 15) | (set ? 16 : 0) | (set == n ? 32 : 0);
            return;
        }
        if (is({"vcmovt", "vcmovf"})) {
            const Vector old = pick_all(read(vd, n), n, pt);
            for (unsigned i = 0; i < n; ++i) {
                const unsigned which = extra == 6 ? i : unsigned(extra);
                const bool set = which < 6 && (conditions >> which & 1);
                r[i] = set == (op == "vcmovt") ? x[i] : old[i];
            }
            return write(vd, n, r);
        }

        if (op == "vrot") {
            const unsigned cosine = unsigned(extra) % 4, sine = unsigned(extra) / 4 % 4;
            const uint32_t angle = v[place(vs, 1, 0)];
            bool missing = false;
            uint32_t value = function("vsin", pick({angle}, 1, Terms(s).positive(), 0, &missing));
            if (extra & 16) value = negated(value);
            if (missing) value = 0;
            for (unsigned i = 0; i < 4; ++i) r[i] = i == sine || sine == cosine ? value : 0;
            uint32_t from = angle;
            for (unsigned i = 0; i < n; ++i) if (place(vd, n, i) == place(vs, 1, 0)) from = r[i];
            r[cosine] = function("vcos", from);
            for (unsigned i = 0; i < n; ++i) if (i != cosine) write_lane(vd, n, i, r[i], i, true);
            v[place(vd, n, cosine)] = r[cosine];
            return;
        }

        matrices(op, n, vd, vs, vt);
    }

    void matrices(const std::string& op, unsigned n, unsigned vd, unsigned vs, unsigned vt) {
        Vector a[4] = {}, b[4] = {}, r[4] = {};
        for (unsigned k = 0; k < n; ++k) {
            a[k] = read(vector(vs, k), n);
            b[k] = read(vector(vt, k), n);
        }
        const Terms ps(s), pt(t);
        if (op == "vtfm" || op == "vhtfm") {
            Vector x = read(vt, n);
            Terms q = pt;
            for (unsigned i = 0; i < 4; ++i) {
                if (i < n - (op == "vhtfm" ? 1 : 0)) continue;
                q.constant[i] = true;
                q.lane[i] = op == "vhtfm" && i == n - 1 ? 1 : 0;
            }
            const Vector last = pick_all(x, 4, q);
            if (op == "vhtfm") x[n - 1] = raw(1.0f);
            Vector out = {};
            for (unsigned k = 0; k < n; ++k) out[k] = k == n - 1 ? dot(pick_all(a[k], 4, ps), last) : dot(a[k], x);
            return write_last(vd, n, out);
        }
        for (unsigned k = 0; k < n; ++k) {
            const bool end = k == n - 1;
            for (unsigned i = 0; i < n; ++i) {
                if (op == "vmmul") r[k][i] = end && i == n - 1 ? dot(pick_all(a[i], 4, ps), pick_all(b[k], 4, pt)) : dot(a[i], b[k]);
                if (op == "vmmov") r[k][i] = end ? pick(a[k], 4, ps, i) : a[k][i];
                if (op == "vmscl") {
                    const unsigned row = vt / 32;
                    Vector scale = {};
                    scale[row] = v[place(vt, 1, 0)];
                    r[k][i] = end ? product(pick(a[k], 4, ps, i), pick(scale, 4, Terms(t).lanes({row, row, row, row}), i)) : product(a[k][i], scale[row]);
                }
                if (op == "vmidt" || op == "vmzero" || op == "vmone") {
                    const unsigned c = op == "vmone" || (op == "vmidt" && i == k) ? 1 : 0;
                    r[k][i] = end ? pick({}, 4, Terms(s).constants({c, c, c, c}), i) : raw(float(c));
                }
            }
        }
        for (unsigned k = 0; k < n; ++k) {
            if (k + 1 < n) for (unsigned i = 0; i < n; ++i) v[place(vector(vd, k), n, i)] = r[k][i];
            else if (op == "vmmul") write_last(vector(vd, k), n, r[k]);
            else write(vector(vd, k), n, r[k], op == "vmscl" || op == "vmmov");
        }
    }
};

}  // namespace vfpu_reference
