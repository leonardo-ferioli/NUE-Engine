// The vector registers as the architecture describes them, element by element in the guest's order: the reference of these tests. It knows nothing of lanes that run
// backwards. The definitions were also held against every result of Andrew Church's cell-ppu.s (cell_results.hpp has them), which ran on a Cell.
#pragma once
#include <array>
#include <cstdint>
#include <limits>

namespace nue::legacy::ppc::test {

using Bytes = std::array<uint8_t, 16>;                                  // byte 0 is the first one

struct Vectors {
    std::array<Bytes, 32> v{};
    uint32_t cr = 0, vscr = 0, fpscr = 0;
    uint32_t cr6() const { return cr >> 4 & 15; }
    void set_cr6(uint32_t bits) { cr = (cr & ~0xF0u) | bits << 4; }
};

template <class T> T element(const Bytes& r, int n) {
    uint64_t v = 0;
    for (size_t k = 0; k < sizeof(T); ++k) v = v << 8 | r[size_t(n) * sizeof(T) + k];
    return T(v);
}
template <class T> void set_element(Bytes& r, int n, int64_t v) {
    for (size_t k = 0; k < sizeof(T); ++k) r[size_t(n) * sizeof(T) + k] = uint8_t(uint64_t(v) >> (8 * (sizeof(T) - 1 - k)));
}
inline Bytes words(uint32_t w0, uint32_t w1, uint32_t w2, uint32_t w3) {
    Bytes r{};
    const uint32_t w[4] = {w0, w1, w2, w3};
    for (int n = 0; n < 4; ++n) set_element<uint32_t>(r, n, w[n]);
    return r;
}

// How sure the model is of a word of the result.
enum class Match : uint8_t { Bits, AnyNaN, SmallestOrZero, Near };

// One instruction at work: its operands as they were, and what it leaves.
struct Work {
    Bytes a{}, b{}, c{}, d{};
    int number = 0;
    bool sat = false, record = false;
    uint32_t cr6 = 0;
    Match match[4] = {};

    template <class T> static constexpr int count = int(16 / sizeof(T));
    template <class T> int64_t A(int n) const { return element<T>(a, n); }
    template <class T> int64_t B(int n) const { return element<T>(b, n); }
    template <class T> int64_t C(int n) const { return element<T>(c, n); }
    template <class T, class F> void each(F value) { for (int n = 0; n < count<T>; ++n) set_element<T>(d, n, int64_t(value(n))); }
    // The nearest number that T holds, and SAT when that is another one.
    template <class T> int64_t cut(int64_t v) {
        const int64_t low = (std::numeric_limits<T>::min)(), high = (std::numeric_limits<T>::max)(), r = v < low ? low : v > high ? high : v;
        sat |= r != v;
        return r;
    }
    void summary() { cr6 = (d == words(~0u, ~0u, ~0u, ~0u) ? 8u : 0u) | (d == Bytes{} ? 2u : 0u); }
};

}  // namespace nue::legacy::ppc::test
