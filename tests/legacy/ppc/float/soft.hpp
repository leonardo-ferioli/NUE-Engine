// Floating point with integers only: what an operation gives when it is computed exactly and rounded once, in each of the four modes. The reference of these tests. It
// uses nothing of the host's floating point, so the host's modes do not reach it and its mistakes are not repeated here.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <utility>

namespace nue::legacy::ppc::test {

inline constexpr uint64_t kSign = 0x8000000000000000ull, kInfinity = 0x7FF0000000000000ull, kFraction = 0x000FFFFFFFFFFFFFull, kDefaultNaN = 0x7FF8000000000000ull;

inline bool is_nan(uint64_t d) { return (d & ~kSign) > kInfinity; }
inline bool is_infinite(uint64_t d) { return (d & ~kSign) == kInfinity; }
inline bool is_denormal(uint64_t d) { return !(d & kInfinity) && (d & kFraction); }

// ---- 256 bits, enough for a product and what is added to it, with everything further down kept as one bit
struct Big {
    uint64_t w[4] = {};
    static Big of(unsigned __int128 v) { Big b; b.w[0] = uint64_t(v); b.w[1] = uint64_t(v >> 64); return b; }
    bool bit(int n) const { return n >= 0 && n < 256 && (w[n / 64] >> (n % 64) & 1); }
    int top() const {                                                   // the highest bit that is set, or -1
        for (int k = 3; k >= 0; --k) if (w[k]) return k * 64 + 63 - __builtin_clzll(w[k]);
        return -1;
    }
    bool any_below(int n) const {
        for (int k = 0; k < 4 && k * 64 < n; ++k) if (n - k * 64 >= 64 ? w[k] : w[k] & ((1ull << (n - k * 64)) - 1)) return true;
        return false;
    }
    Big left(int n) const {
        Big r;
        for (int k = n / 64; k < 4; ++k) {
            r.w[k] = w[k - n / 64] << (n % 64);
            if (n % 64 && k > n / 64) r.w[k] |= w[k - n / 64 - 1] >> (64 - n % 64);
        }
        return r;
    }
    Big right(int n) const {
        Big r;
        for (int k = 0; k + n / 64 < 4; ++k) {
            r.w[k] = w[k + n / 64] >> (n % 64);
            if (n % 64 && k + n / 64 + 1 < 4) r.w[k] |= w[k + n / 64 + 1] << (64 - n % 64);
        }
        return r;
    }
    bool operator<(const Big& o) const {
        for (int k = 3; k >= 0; --k) if (w[k] != o.w[k]) return w[k] < o.w[k];
        return false;
    }
    Big operator+(const Big& o) const {
        Big r;
        unsigned __int128 carry = 0;
        for (int k = 0; k < 4; ++k) { carry += w[k]; carry += o.w[k]; r.w[k] = uint64_t(carry); carry >>= 64; }
        return r;
    }
    Big operator-(const Big& o) const {
        Big r;
        uint64_t borrow = 0;
        for (int k = 0; k < 4; ++k) {
            const unsigned __int128 d = (unsigned __int128)w[k] - o.w[k] - borrow;
            r.w[k] = uint64_t(d);
            borrow = uint64_t(d >> 64) & 1;
        }
        return r;
    }
};

struct Exact { bool negative = false; int exponent = 0; Big m; };       // m * 2^exponent

struct Parts { bool negative = false; int exponent = 0; uint64_t m = 0; };
inline Parts parts(uint64_t d) {                                        // of a number
    const int e = int(d >> 52 & 0x7FF);
    return {d >> 63 != 0, (e ? e : 1) - 1075, e ? (d & kFraction) | 1ull << 52 : d & kFraction};
}
inline Exact exact(const Parts& p) { return {p.negative, p.exponent, Big::of(p.m)}; }

inline Exact sum(Exact x, Exact y) {
    if (x.m.top() < 0) return y;
    if (y.m.top() < 0) return x;
    if (x.m.top() + x.exponent < y.m.top() + y.exponent) std::swap(x, y);
    const int up = 250 - x.m.top();
    x.m = x.m.left(up);
    x.exponent -= up;
    if (const int down = x.exponent - y.exponent; down <= 0) y.m = y.m.left(-down);
    else {
        const bool lost = y.m.any_below(down);
        y.m = y.m.right(down);
        if (lost) y.m.w[0] |= 1;                                        // far below the bits that count: only that there is something matters
    }
    Exact r;
    r.exponent = x.exponent;
    if (x.negative != y.negative && x.m < y.m) std::swap(x, y);
    r.negative = x.negative;
    r.m = x.negative == y.negative ? x.m + y.m : x.m - y.m;
    return r;
}

// ---- operations on the bits of doubles. Mode: 0 nearest, 1 to zero, 2 up, 3 down, as in FPSCR.
class Soft {
public:
    int mode = 0;
    bool single = false;                                                // the result is rounded to a single, and given as the double with its value
    bool flush = false;                                                 // what is denormal before rounding becomes 0
    bool cut_factor = false;                                            // the 750 family's 25 bits of C
    bool edge = false;                                                  // told back: `flush` made it 0, and rounding could have brought it over the line

    uint64_t round(const Exact& x) {
        const int precision = single ? 24 : 53, top = x.m.top() + x.exponent, smallest = single ? -126 : -1022;
        if (x.m.top() < 0) return zero(x.negative);
        if (top < smallest && flush) {
            edge = top == smallest - 1 && x.m.top() >= precision - 1;
            for (int k = 0; k < precision; ++k) edge = edge && x.m.bit(x.m.top() - k);
            return zero(x.negative);
        }
        const int last = top < smallest ? smallest - precision + 1 : top - precision + 1;                   // what the last bit of the result is worth, as a power of two
        const int cut = last - x.exponent;
        const bool half = x.m.bit(cut - 1), rest = cut > 1 && x.m.any_below(cut - 1);
        uint64_t v = (cut >= 0 ? x.m.right(cut) : x.m.left(-cut)).w[0];
        const bool away = mode == 0 ? half && (rest || (v & 1)) : mode == 1 ? false : (half || rest) && x.negative == (mode == 3);
        v += away;
        if (v == 0) return zero(x.negative);
        const int first = 63 - __builtin_clzll(v) + last;
        if (first > (single ? 127 : 1023)) {
            const bool infinite = mode == 0 || (mode != 1 && x.negative == (mode == 3));
            return (x.negative ? kSign : 0) | (infinite ? kInfinity : single ? 0x47EFFFFFE0000000ull : kInfinity - 1);
        }
        return (x.negative ? kSign : 0) | pack(v, last);
    }

    // The first of the operands that is a NaN, made quiet. A single-precision instruction keeps the bits that a single has.
    uint64_t nan(std::initializer_list<uint64_t> operands) const {
        uint64_t r = kDefaultNaN;
        for (const uint64_t d : operands) if (is_nan(d)) { r = d | 0x0008000000000000ull; break; }
        return single ? r & ~0x1FFFFFFFull : r;
    }
    uint64_t round(uint64_t b) {
        if (is_nan(b)) return nan({b});
        if (is_infinite(b) || !(b & ~kSign)) return b;
        return round(exact(parts(b)));
    }
    uint64_t add(uint64_t a, uint64_t b) { return is_nan(a) || is_nan(b) ? nan({a, b}) : add_to(a, exact_of(a), b); }
    uint64_t multiply(uint64_t a, uint64_t c) {
        if (is_nan(a) || is_nan(c) || no_product(a, c)) return nan({a, c});
        const bool negative = (a ^ c) >> 63;
        if (is_infinite(a) || is_infinite(c)) return (negative ? kSign : 0) | kInfinity;
        const Exact p = product(a, c);
        return p.m.top() < 0 ? zero(negative) : round(p);
    }
    uint64_t multiply_add(uint64_t a, uint64_t c, uint64_t b, bool subtract) {
        if (is_nan(a) || is_nan(b) || is_nan(c) || no_product(a, c)) return nan({a, b, c});
        const uint64_t p = ((a ^ c) & kSign) | (is_infinite(a) || is_infinite(c) ? kInfinity : 0);          // its sign, and whether it is infinite
        return add_to(p, is_infinite(p) ? Exact{} : product(a, c), subtract ? b ^ kSign : b);
    }
    uint64_t divide(uint64_t a, uint64_t b) {
        const bool zero_a = !(a & ~kSign), zero_b = !(b & ~kSign), negative = (a ^ b) >> 63;
        if (is_nan(a) || is_nan(b) || (zero_a && zero_b) || (is_infinite(a) && is_infinite(b))) return nan({a, b});
        if (is_infinite(a) || zero_b) return (negative ? kSign : 0) | kInfinity;
        if (zero_a || is_infinite(b)) return zero(negative);
        const Parts x = whole(a), y = whole(b);
        unsigned __int128 quotient = 0;                                 // of x.m << 74, a bit at a time: a division of 128 bits is a library function that Windows does not have
        uint64_t left = 0;
        for (int k = 126; k >= 0; --k) {
            left = left << 1 | (k >= 74 ? x.m >> (k - 74) & 1 : 0);
            if (left >= y.m) { left -= y.m; quotient |= (unsigned __int128)1 << k; }
        }
        return round(Exact{negative, x.exponent - y.exponent - 75, Big::of(quotient << 1 | (left != 0))});
    }
    uint64_t root(uint64_t b) {
        if (is_nan(b)) return nan({b});
        if (!(b & ~kSign)) return b;
        if (b >> 63) return kDefaultNaN;
        if (is_infinite(b)) return b;
        const Parts x = whole(b);
        const int up = (x.exponent - 74) & 1 ? 73 : 74;
        const unsigned __int128 n = (unsigned __int128)x.m << up;
        unsigned __int128 r = 0;
        for (int k = 63; k >= 0; --k) { const unsigned __int128 t = r | (unsigned __int128)1 << k; if (t * t <= n) r = t; }
        return round(Exact{false, (x.exponent - up) / 2 - 1, Big::of(r << 1 | (r * r != n))});
    }

private:
    static uint64_t zero(bool negative) { return negative ? kSign : 0; }
    static bool no_product(uint64_t a, uint64_t c) { return (is_infinite(a) && !(c & ~kSign)) || (is_infinite(c) && !(a & ~kSign)); }
    static Exact exact_of(uint64_t d) { return is_infinite(d) ? Exact{} : exact(parts(d)); }
    static Parts whole(uint64_t d) {                                    // with 53 bits, denormal numbers too
        Parts p = parts(d);
        const int up = __builtin_clzll(p.m) - 11;
        p.m <<= up;
        p.exponent -= up;
        return p;
    }
    static uint64_t pack(uint64_t v, int last) {
        const int first = 63 - __builtin_clzll(v), e = first + last;
        if (e < -1022) return v << (last + 1074);
        return uint64_t(e + 1023) << 52 | ((first > 52 ? v >> (first - 52) : v << (52 - first)) & kFraction);
    }
    Exact product(uint64_t a, uint64_t c) const {
        const Parts x = parts(a);
        Parts y = parts(c);
        if (cut_factor && y.m >> 25) {
            const uint64_t unit = 1ull << (63 - __builtin_clzll(y.m) - 24);
            y.m = (y.m & ~(unit - 1)) + (y.m & (unit >> 1) ? unit : 0);
        }
        return {x.negative != y.negative, x.exponent + y.exponent, Big::of((unsigned __int128)x.m * y.m)};
    }
    // x + b, for an x that is the double a or, exactly, a product; a says its sign and whether it is infinite.
    uint64_t add_to(uint64_t a, const Exact& x, uint64_t b) {
        if (is_infinite(a) && is_infinite(b)) return (a ^ b) >> 63 ? nan({}) : a;
        if (is_infinite(a)) return a;
        if (is_infinite(b)) return b;
        const Exact y = exact(parts(b));
        if (x.m.top() < 0 && y.m.top() < 0) return a >> 63 == b >> 63 ? zero(a >> 63) : zero(mode == 3);
        const Exact r = sum(x, y);
        return r.m.top() < 0 ? zero(mode == 3) : round(r);
    }
};

// A whole number of `bits` bits in the given mode: what does not fit becomes the nearest that does, a NaN the lowest one.
inline int64_t soft_integer(uint64_t d, int bits, int mode) {
    const int64_t lowest = bits == 32 ? INT32_MIN : INT64_MIN, highest = bits == 32 ? INT32_MAX : INT64_MAX;
    if (is_nan(d)) return lowest;
    const Parts p = parts(d);
    if (is_infinite(d) || p.exponent > 11) return p.negative ? lowest : highest;
    unsigned __int128 v = p.m;
    if (p.exponent >= 0) v <<= p.exponent;
    else {
        const int cut = -p.exponent > 60 ? 60 : -p.exponent;            // further down there are only zeros, and "something"
        const bool half = p.m >> (cut - 1) & 1, rest = (p.m & ((1ull << (cut - 1)) - 1)) != 0;
        v >>= cut;
        v += mode == 0 ? half && (rest || (v & 1)) : mode == 1 ? 0 : (half || rest) && p.negative == (mode == 3);
    }
    if (p.negative) return v > (unsigned __int128)1 << (bits - 1) ? lowest : int64_t(-uint64_t(v));
    return v >> (bits - 1) ? highest : int64_t(v);
}
inline uint64_t soft_from_integer(int64_t n, int mode) {
    Soft s;
    s.mode = mode;
    return n == 0 ? 0 : s.round(Exact{n < 0, 0, Big::of(n < 0 ? -uint64_t(n) : uint64_t(n))});
}
// The four bits of a comparison: less, greater, equal, unordered.
inline uint32_t soft_compare(uint64_t a, uint64_t b) {
    if (is_nan(a) || is_nan(b)) return 1;
    const auto place = [](uint64_t d) { return d >> 63 ? -int64_t(d & ~kSign) : int64_t(d); };
    return place(a) < place(b) ? 8 : place(a) > place(b) ? 4 : 2;
}
// Whether a single has this value. NaNs, infinities and zeros count.
inline bool is_single(uint64_t d) {
    Soft s;
    s.single = true;
    return is_nan(d) || s.round(d) == d;
}

}  // namespace nue::legacy::ppc::test
