// Numbers to ask with, and FPSCR while they are asked. The edges are where hosts and console part: zeros, numbers too small to be normal, the smallest and the largest normal
// ones, infinities, NaNs that signal and that do not, the ends of the integers; and the random ones keep near each other or near an end of the range.
#pragma once
#include "a32/vfp/model.hpp"
#include "nue_legacy/arm/a32/run.hpp"

#include <bit>
#include <cstdio>
#include <vector>

namespace vfp_test {

inline constexpr uint32_t kNearest = 0, kUp = 1u << 22, kDown = 2u << 22, kToZero = 3u << 22;
// Every rounding, with and without flush to zero and default NaN. The console's own programs have both on.
inline std::vector<uint32_t> modes() {
    std::vector<uint32_t> out;
    for (const uint32_t handling : {kFlush | kDefaultNan, 0u, kFlush, kDefaultNan}) for (const uint32_t rounding : {kNearest, kUp, kDown, kToZero}) out.push_back(handling | rounding);
    return out;
}
// The host's mode as recompiled code has it, and its own again at the end.
class Mode {
public:
    Mode(nue::legacy::arm::A32Context& c, uint32_t fpscr) : c_(c) { nue::legacy::arm::a32_set_fpscr(c, fpscr); }
    ~Mode() { nue::legacy::arm::a32_set_fpscr(c_, 0); }
    Mode(const Mode&) = delete;
    Mode& operator=(const Mode&) = delete;
private:
    nue::legacy::arm::A32Context& c_;
};

template <class F> struct Kind;
template <> struct Kind<float> { using Word = uint32_t; static constexpr Format format = kSingle; static constexpr const char* name = "f32"; };
template <> struct Kind<double> { using Word = uint64_t; static constexpr Format format = kDouble; static constexpr const char* name = "f64"; };
template <class F> F number(uint64_t w) { return std::bit_cast<F>(typename Kind<F>::Word(w)); }
template <class F> uint64_t word(F v) { return std::bit_cast<typename Kind<F>::Word>(v); }

class Random {                                                              // the same on every host: a shift register of Marsaglia's
public:
    explicit Random(uint64_t seed) : state_(seed) {}
    uint64_t operator()() { state_ ^= state_ << 13; state_ ^= state_ >> 7; state_ ^= state_ << 17; return state_; }
    uint32_t below(uint32_t n) { return uint32_t((*this)() >> 32) % n; }
private:
    uint64_t state_;
};

// Without their signs: `few` for the cubes of three operands.
inline std::vector<uint64_t> sizes(Format f, bool few) {
    const uint64_t one = uint64_t(f.bias) << f.fraction, step = uint64_t(1) << f.fraction, smallest = step, end = infinity(f);
    std::vector<uint64_t> v = {0, 1, smallest - 1, smallest, one, one + 1, end - 1, end, end | 1, default_nan(f) | 5};
    if (few) return v;
    for (const uint64_t w : {uint64_t(2), smallest / 2, smallest + 1, 2 * smallest - 1, 2 * smallest, one - 1, one + step / 2, one + step, one - step, one + step / 2 + 1, one + step + step / 2,
                             end - 2, end - step, end - step - 1, end - step + 1, end | (quiet_bit(f) - 1), default_nan(f), sign_of(f) - 1}) v.push_back(w);
    for (const int e : {-1, 1, 23, 24, 25, 30, 31, 32, 33, 52, 53, 54, -f.bias / 2, -f.bias / 2 - 1, f.bias / 2, f.bias / 2 + 1, 1 - f.bias + f.fraction, 2 - f.bias + f.fraction, -f.fraction - 1, -f.fraction})
        for (const uint64_t fraction : {uint64_t(0), uint64_t(1), step - 1}) v.push_back((uint64_t(e + f.bias) << f.fraction) + fraction);
    return v;
}
inline std::vector<uint64_t> edges(Format f, bool few = false) {
    std::vector<uint64_t> v = sizes(f, few);
    for (size_t n = v.size(); n-- > 0;) v.push_back(v[n] | sign_of(f));
    return v;
}
// A normal number, mostly of a size like `like`, and now and then with few bits set, so that results fall between two numbers exactly.
inline uint64_t random_near(Format f, uint64_t like, Random& random) {
    const int spread = int(random.below(2 * uint32_t(f.fraction) + 9)) - f.fraction - 4, highest = 2 * f.bias;
    int exponent = int(size_of(f, like) >> f.fraction) + spread;
    exponent = exponent < 1 ? 1 : exponent > highest ? highest : exponent;
    uint64_t fraction = random() & ((uint64_t(1) << f.fraction) - 1);
    if (random.below(3) == 0) fraction &= ~uint64_t(0) << random.below(uint32_t(f.fraction));
    return uint64_t(exponent) << f.fraction | fraction | (random() & sign_of(f));
}

// Complains about the first few, and counts all.
struct Complaints {
    const char* what;
    int count = 0;
    void operator()(uint32_t fpscr, uint64_t d, uint64_t n, uint64_t m, uint64_t got, uint32_t got_flags, uint64_t wanted, uint32_t wanted_flags) {
        if (++count <= 5)
            std::printf("  %s with FPSCR %08x: %llx, %llx, %llx is %llx with flags %x, and not %llx with %x\n", what, fpscr, static_cast<unsigned long long>(d), static_cast<unsigned long long>(n),
                static_cast<unsigned long long>(m), static_cast<unsigned long long>(got), got_flags, static_cast<unsigned long long>(wanted), wanted_flags);
    }
};

}  // namespace vfp_test
