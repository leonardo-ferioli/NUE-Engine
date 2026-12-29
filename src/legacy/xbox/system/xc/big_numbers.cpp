#include "xc/big_numbers.hpp"

#include <algorithm>
#include <bit>

namespace nue::legacy::xbox::system::xc {
namespace {

std::span<const uint32_t> without_zeros(std::span<const uint32_t> n) {
    while (!n.empty() && !n.back()) n = n.first(n.size() - 1);
    return n;
}
}  // namespace

Number number(const uint8_t* bytes, uint32_t words) {
    Number n(words);
    for (uint32_t i = 0; i < words; ++i, bytes += 4) n[i] = bytes[0] | uint32_t(bytes[1]) << 8 | uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
    return n;
}
void store(const Number& n, uint8_t* bytes, uint32_t words) {
    for (uint32_t i = 0; i < words * 4; ++i) bytes[i] = i / 4 < n.size() ? uint8_t(n[i / 4] >> (i % 4 * 8)) : uint8_t(0);
}

bool is_zero(std::span<const uint32_t> n) { return without_zeros(n).empty(); }
int compare(std::span<const uint32_t> a, std::span<const uint32_t> b) {
    a = without_zeros(a);
    b = without_zeros(b);
    if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
    for (size_t n = a.size(); n-- > 0;) if (a[n] != b[n]) return a[n] < b[n] ? -1 : 1;
    return 0;
}

Number sum(const Number& a, const Number& b) {
    Number out(std::max(a.size(), b.size()) + 1);
    uint64_t carry = 0;
    for (size_t n = 0; n < out.size(); ++n) {
        carry += uint64_t(n < a.size() ? a[n] : 0) + (n < b.size() ? b[n] : 0);
        out[n] = uint32_t(carry);
        carry >>= 32;
    }
    return out;
}
Number difference(const Number& a, const Number& b) {
    Number out(a.size());
    uint64_t borrow = 0;
    for (size_t n = 0; n < out.size(); ++n) {
        const uint64_t v = uint64_t(a[n]) - (n < b.size() ? b[n] : 0) - borrow;
        out[n] = uint32_t(v);
        borrow = v >> 63;
    }
    return out;
}
Number product(const Number& a, const Number& b) {
    Number out(a.size() + b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        uint64_t carry = 0;
        for (size_t j = 0; j < b.size(); ++j) {
            carry += uint64_t(a[i]) * b[j] + out[i + j];
            out[i + j] = uint32_t(carry);
            carry >>= 32;
        }
        out[i + b.size()] = uint32_t(carry);
    }
    return out;
}

// Long division, word by word (Knuth, "The Art of Computer Programming", volume 2, 4.3.1, algorithm D). Both are turned so that the divisor's top bit is set; then a digit
// guessed from two words is at most 2 too large before it is looked at more closely, and at most 1 afterwards.
Number remainder(Number a, const Number& divisor) {
    const std::span<const uint32_t> d = without_zeros(divisor);
    const size_t size = d.size();
    if (compare(a, d) < 0) { a.resize(size); return a; }    // what is cut off are zeros
    if (size == 1) {
        uint64_t rest = 0;
        for (size_t n = a.size(); n-- > 0;) rest = (rest << 32 | a[n]) % d[0];
        return {uint32_t(rest)};
    }
    const int shift = std::countl_zero(d.back());
    const auto turned = [shift](uint32_t high, uint32_t low) { return uint32_t((uint64_t(high) << 32 | low) << shift >> 32); };
    Number v(size);
    for (size_t n = size; n-- > 0;) v[n] = turned(d[n], n ? d[n - 1] : 0);
    a.push_back(0);
    for (size_t n = a.size(); n-- > 0;) a[n] = turned(a[n], n ? a[n - 1] : 0);

    for (size_t at = a.size() - size; at-- > 0;) {
        const uint64_t top = uint64_t(a[at + size]) << 32 | a[at + size - 1];
        uint64_t digit = top / v[size - 1], rest = top % v[size - 1];
        while (digit >> 32 || digit * v[size - 2] > (rest << 32 | a[at + size - 2])) {
            --digit;
            rest += v[size - 1];
            if (rest >> 32) break;
        }
        uint64_t carry = 0, borrow = 0;
        for (size_t n = 0; n < size; ++n) {
            carry += digit * v[n];
            const uint64_t left = uint64_t(a[at + n]) - uint32_t(carry) - borrow;
            a[at + n] = uint32_t(left);
            borrow = left >> 63;
            carry >>= 32;
        }
        const uint64_t left = uint64_t(a[at + size]) - carry - borrow;
        a[at + size] = uint32_t(left);
        if (left >> 63) {                                   // one too many after all
            carry = 0;
            for (size_t n = 0; n < size; ++n) {
                carry += uint64_t(a[at + n]) + v[n];
                a[at + n] = uint32_t(carry);
                carry >>= 32;
            }
            a[at + size] += uint32_t(carry);
        }
    }
    Number out(size);
    for (size_t n = 0; n < size; ++n) out[n] = uint32_t((uint64_t(a[n + 1]) << 32 | a[n]) >> shift);
    return out;
}

Number power(const Number& base, const Number& exponent, const Number& modulus) {
    Number out = remainder({1}, modulus);
    const Number b = remainder(base, modulus);
    bool begun = false;
    for (size_t n = exponent.size() * 32; n-- > 0;) {
        if (begun) out = remainder(product(out, out), modulus);
        if (!(exponent[n / 32] >> (n % 32) & 1)) continue;
        out = begun ? remainder(product(out, b), modulus) : b;
        begun = true;
    }
    return out;
}

}  // namespace nue::legacy::xbox::system::xc
