// Numbers to ask with. The edges are where a host and the console part: zeros, numbers too small to be normal, the smallest and the largest normal ones, infinities, NaNs
// that signal and that do not, the ends of the integers; the random ones keep near each other or near an end of the range.
#pragma once
#include "a64/float/model.hpp"

#include <vector>

namespace float_test {

class Random {                                                              // the same on every host: a shift register of Marsaglia's
public:
    explicit Random(uint64_t seed) : state_(seed) {}
    uint64_t operator()() { state_ ^= state_ << 13; state_ ^= state_ >> 7; state_ ^= state_ << 17; return state_; }
    uint32_t below(uint32_t n) { return uint32_t((*this)() >> 32) % n; }
private:
    uint64_t state_;
};

inline std::vector<uint64_t> modes(bool halves) {                           // FPCR: each direction, with and without flush to zero, default NaN and the other half format
    std::vector<uint64_t> out;
    for (uint64_t handling = 0; handling < (halves ? 8 : 4); ++handling) for (uint64_t direction = 0; direction < 4; ++direction) out.push_back(handling << 24 | direction << 22);
    return out;
}

// `few` for the cubes of three operands.
template <class W> std::vector<W> edges(bool few) {
    using B = exact::Bits<W>;
    const W one = W(W(B::kBias) << B::kFraction), step = B::kHidden, end = B::kInfinity;
    std::vector<W> v = {0, 1, W(step - 1), step, one, W(one + 1), W(end - 1), end, W(end | 1), W(B::kNan | 5)};
    if (!few) {
        for (const W w : {W(2), W(step / 2), W(step + 1), W(2 * step - 1), W(2 * step), W(one - 1), W(one + step / 2), W(one + step), W(one - step), W(one + step / 2 + 1), W(one + step + step / 2),
                          W(end - 2), W(end - step), W(end - step - 1), W(end - step + 1), W(end | (B::kQuiet - 1)), B::kNan, W(B::kSign - 1)}) v.push_back(w);
        for (const int e : {-1, 1, 8, 23, 24, 25, 30, 31, 32, 33, 52, 53, 62, 63, 64, -B::kBias / 2, -B::kBias / 2 - 1, B::kBias / 2, B::kBias / 2 + 1, 1 - B::kBias + B::kFraction, 2 - B::kBias + B::kFraction, -B::kFraction - 1, -B::kFraction})
            if (e > -B::kBias && e <= B::kBias) for (const W fraction : {W(0), W(1), W(step - 1)}) v.push_back(W((W(e + B::kBias) << B::kFraction) + fraction));
    }
    for (size_t n = v.size(); n-- > 0;) v.push_back(W(v[n] | B::kSign));
    return v;
}
template <class W> W near_number(Random& r, uint64_t like) {                // any fraction, an exponent near that of `like`
    using B = exact::Bits<W>;
    const int all = 2 * B::kBias, exponent = int(like % uint64_t(all)) + int(r.below(9)) - 4;
    return W(W(r()) & W(B::kSign | (B::kHidden - 1))) | W(W(exponent < 0 ? 0 : exponent > all ? all : exponent) << B::kFraction);
}
// Whole numbers and halves of them near a power of two, up to the ends of the integers and beyond, moved by `behind` binary places.
template <class W> std::vector<W> near_integers(uint32_t behind) {
    using B = exact::Bits<W>;
    std::vector<W> out;
    uint32_t none = 0;
    for (const int e : {0, 1, 2, 3, 7, 22, 23, 24, 30, 31, 32, 33, 51, 52, 53, 62, 63, 64, 65}) {
        const W middle = exact::from_integer<W>(uint64_t(1) << (e & 63), behind, 64, true, 0, none);
        const W at = e > 63 ? W(middle + (W(64) << B::kFraction)) : middle;                          // 1 << 64 and 1 << 65 do not fit into the function
        for (int by = -4; by <= 4; ++by) out.push_back(W(at + W(by)));
        for (const uint32_t quarters : {1u, 2u, 3u, 5u, 6u, 7u}) if (e < 60) {                       // 2^e and so many quarters
            out.push_back(exact::from_integer<W>((uint64_t(1) << (e + 2)) + quarters, behind + 2, 64, true, 0, none));
            out.push_back(exact::from_integer<W>((uint64_t(1) << (e + 2)) - quarters, behind + 2, 64, true, 0, none));
        }
    }
    for (size_t n = out.size(); n-- > 0;) out.push_back(W(out[n] ^ B::kSign));
    return out;
}
inline std::vector<uint64_t> integers() {
    std::vector<uint64_t> v = {0, 1, 2, 3, ~uint64_t(0), 0x7FFFFFFF, 0x80000000, 0x80000001, 0xFFFFFFFF, 0x5555555555555555, 0x123456789ABCDEF0};
    for (const uint32_t bit : {24u, 25u, 26u, 31u, 32u, 53u, 54u, 55u, 56u, 63u})
        for (int by = -5; by <= 5; ++by) v.push_back((uint64_t(1) << bit) + uint64_t(int64_t(by))), v.push_back(0 - v.back());
    for (const uint32_t bit : {30u, 31u, 40u, 60u, 62u, 63u})                                        // halfway between two singles, two doubles, and one beside
        for (const uint32_t below : {24u, 25u, 53u, 54u}) if (bit > below) for (int by = -1; by <= 1; ++by) {
            v.push_back((uint64_t(1) << bit) + (uint64_t(1) << (bit - below)) + uint64_t(int64_t(by)));
            v.push_back(0 - v.back());
        }
    Random r(77);
    for (int n = 0; n < 300; ++n) { const uint64_t x = r(); v.push_back(x >> r.below(64)); v.push_back(uint64_t(int64_t(x) >> r.below(64))); }
    return v;
}

// What a word is asked: up to three operands, and the flags.
struct Question { uint64_t v[3] = {}, x = 0, nzcv = 0; };
template <class W> std::vector<Question> questions(uint32_t word) {
    std::vector<Question> out;
    Random r(word * 0x9E3779B97F4A7C15ull | 1);
    const uint32_t group = word >> 10 & 3;
    const bool integer = !(word & 0x200000) || !(word >> 10 & 63);
    if ((word & 0xFF000000) == 0x1F000000) {
        const std::vector<W> e = edges<W>(true);
        for (const W a : e) for (const W b : e) for (const W c : e) out.push_back({{a, b, c}});
        for (int k = 0; k < 6000; ++k) {                                                                // a product near its addend, where all depends on rounding once
            const W n = near_number<W>(r, r()), m = near_number<W>(r, k & 1 ? r() : uint64_t(exact::Bits<W>::kBias));
            uint32_t none = 0;
            const W p = exact::mul(n, m, 0, none);
            const W a = k % 3 ? W(W(p ^ exact::Bits<W>::kSign) + W(r.below(3)) - 1) : near_number<W>(r, uint64_t(p & W(~exact::Bits<W>::kSign)) >> exact::Bits<W>::kFraction);
            out.push_back({{n, m, a}});
        }
        return out;
    }
    if (integer) {
        const uint32_t op = word >> 16 & 7;
        if (op == 2 || op == 3 || op == 7) { for (const uint64_t x : integers()) out.push_back({{r(), r(), r()}, x}); return out; }
        const uint32_t behind = word & 0x200000 ? 0 : 64 - (word >> 10 & 63);
        for (const W n : edges<W>(false)) out.push_back({{n}, r()});
        for (const W n : near_integers<W>(behind)) out.push_back({{n}, r()});
        for (int k = 0; k < 500; ++k) out.push_back({{near_number<W>(r, uint64_t(exact::Bits<W>::kBias - behind) + r.below(68) - 2)}, r()});
        return out;
    }
    if (group == 0 && (word >> 12 & 1)) return {{{}, 0, 0}, {{r(), r(), r()}, r(), 15}};                // fmov of a number
    if (group == 0 && (word >> 14 & 1)) {                                                               // one operand: also halfway between two numbers of each smaller format
        for (const W n : edges<W>(false)) out.push_back({{n}});
        for (const W n : near_integers<W>(0)) out.push_back({{n}});
        for (int k = 0; k < 1500; ++k) out.push_back({{near_number<W>(r, r())}});
        if (sizeof(W) == 8) for (const int fraction : {23, 10}) for (int k = 0; k < 3000; ++k) {
            const int bias = fraction == 23 ? 127 : 15, exponent = k % 3 ? int(r.below(uint32_t(2 * bias + 8 + fraction))) - bias - fraction - 4 : k % 2 ? -bias + 1 - int(r.below(4)) : bias - int(r.below(3)) + 1;
            const uint64_t tail = uint64_t(1) << (52 - fraction), half = tail / 2, high = r() & 0x000FFFFFFFFFFFFF & ~(tail - 1), low = k % 5 == 0 ? 0 : k % 5 == 1 ? half : k % 5 == 2 ? half + 1 : k % 5 == 3 ? half - 1 : tail - 1;
            out.push_back({{W((k & 8 ? uint64_t(1) << 63 : 0) | uint64_t(1023 + exponent) << 52 | (k & 16 ? 0x000FFFFFFFFFFFFF & ~(tail - 1) : high) | low)}});
        }
        else for (int k = 0; k < 4000; ++k) {                                                           // singles around the halves
            const uint32_t low = k % 4 == 0 ? 0 : k % 4 == 1 ? 0x1000 : k % 4 == 2 ? 0x1001 : 0xFFF, exponent = 127 - 28 + r.below(48);
            out.push_back({{W((k & 8 ? 1u << 31 : 0) | exponent << 23 | (k & 16 ? 0x7FE000 : uint32_t(r()) & 0x7FE000) | low)}});
        }
        return out;
    }
    const bool all = group == 2 && (word >> 16 & 31) == 2;                                              // comparisons and unusual registers have an interest in fewer
    const std::vector<W> e = edges<W>(!all);
    for (const W n : e) for (const W m : e) out.push_back({{n, m}, 0, r() & 15});
    for (int k = 0; k < 3000; ++k) { const uint64_t like = r(); const W n = near_number<W>(r, like); out.push_back({{n, k % 9 ? near_number<W>(r, k % 3 ? like : r()) : n}, 0, r() & 15}); }
    if (group == 2) for (int k = 0; k < 3000; ++k) {                                                    // results at the lower end of the range
        const uint64_t middle = uint64_t(exact::Bits<W>::kBias) / 2;
        const W n = near_number<W>(r, middle), m = near_number<W>(r, word >> 12 & 1 ? middle * 3 : middle);
        out.push_back({{n, m}});
    }
    return out;
}
inline std::vector<Question> halves() {                                                                  // all there are
    std::vector<Question> out;
    for (uint32_t h = 0; h < 0x10000; ++h) out.push_back({{h | 0xABCD0000}});
    return out;
}

}  // namespace float_test
