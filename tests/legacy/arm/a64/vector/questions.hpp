// The registers that a word is asked with. What they hold depends on what the word reads: whole numbers near the ends of lanes, or floating point where a host and the
// console part (inputs.hpp of the scalar tests). Lanes that a form does not read have the same kind of numbers: they may not matter.
#pragma once
#include "a64/float/inputs.hpp"
#include "a64/vector/forms.hpp"

namespace vector_test {

using float_test::Random;

template <class F> U128 filled(int width, const F& f) {
    U128 r = 0;
    for (int i = 0; i < 128 / width; ++i) put(r, width, i, uint64_t(f(i)));
    return r;
}
inline void whole_numbers(Random& r, State& s) {
    const int width = 8 << r.below(4);
    const uint64_t top = uint64_t(1) << (width - 1);
    const uint64_t edges[] = {0, 1, 2, top, top - 1, top + 1, top - 2, mask(width), mask(width) - 1};
    U128 before = 0;
    for (U128& v : s.v) {
        const uint32_t how = r.below(4);                                                          // one register is all edges, another all small: both ends meet
        v = filled(width, [&](int i) -> uint64_t {
            switch (how ? r.below(6) : 0) {
                case 0: return edges[r.below(9)];
                case 1: return uint64_t(int64_t(r.below(141)) - 70);                              // shifts by a register, both ways and beyond the lane
                case 2: return get(before, width, i);
                case 3: return r() >> r.below(64);
                default: return r();
            }
        });
        before = v;
    }
}
template <class W> void numbers(Random& r, State& s, uint32_t behind) {
    using B = exact::Bits<W>;
    static const std::vector<W> few = float_test::edges<W>(true), all = float_test::edges<W>(false);
    thread_local std::vector<W> whole;
    thread_local uint32_t of = ~0u;
    if (of != behind) whole = float_test::near_integers<W>(behind), of = behind;
    const int width = int(sizeof(W)) * 8, dropped = sizeof(W) == 8 ? 29 : 13, bias = sizeof(W) == 8 ? 127 : 15, digits = sizeof(W) == 8 ? 23 : 10;       // of the next smaller format
    const uint32_t how = r.below(8);
    const uint64_t like = r();
    int which = 0;
    for (U128& v : s.v) {
        ++which;
        v = filled(width, [&](int) -> W {
            const uint32_t pick = r.below(8);
            switch (how) {
                case 0: return few[r.below(uint32_t(few.size()))];
                case 1: return whole[r.below(uint32_t(whole.size()))];
                case 2: {                                                                        // at the edges of the smaller format, and halfway between two of its numbers
                    const uint64_t low = pick == 0 ? 0 : pick == 1 ? uint64_t(1) << (dropped - 1) : pick == 2 ? (uint64_t(1) << (dropped - 1)) + 1 : pick == 3 ? (uint64_t(1) << (dropped - 1)) - 1 : r() & mask(dropped);
                    const int exponent = B::kBias - bias - digits - 2 + int(r.below(uint32_t(2 * bias + digits + 5)));
                    return W(W(r() & 1) << (width - 1) | W(exponent) << B::kFraction | (W(r()) & W(B::kHidden - 1) & ~W(mask(dropped))) | W(low));
                }
                case 3: return float_test::near_number<W>(r, which == 3 ? uint64_t(2 * B::kBias) - like % uint64_t(2 * B::kBias) : which == 1 ? uint64_t(B::kBias) : like);     // n * m near 1, and d too
                case 4: return pick ? float_test::near_number<W>(r, like) : all[r.below(uint32_t(all.size()))];
                case 5: return pick > 3 ? float_test::near_number<W>(r, r()) : all[r.below(uint32_t(all.size()))];
                default: return pick ? float_test::near_number<W>(r, uint64_t(B::kBias) - behind + r.below(8)) : few[r.below(uint32_t(few.size()))];                             // sums that come out near each other
            }
        });
    }
}

struct Asked { std::vector<State> states; std::vector<uint64_t> modes; };
inline Asked questions(uint32_t word) {
    Asked out;
    const Kind k = kind(word);
    Random r(word * 0x9E3779B97F4A7C15ull | 1);
    const uint32_t behind = k != Kind::Integers && shifts_by_number(word) ? (bits(word, 22, 22) ? 128 : 64) - bits(word, 22, 16) : 0;
    const uint32_t count = k == Kind::Integers ? 240 : k == Kind::Halves ? 8192 + 64 : k == Kind::FromIntegers ? 300 : 600;
    for (uint32_t n = 0; n < count; ++n) {
        State s{};
        if (k == Kind::Singles) numbers<uint32_t>(r, s, behind);
        else if (k == Kind::Doubles) numbers<uint64_t>(r, s, behind);
        else whole_numbers(r, s);
        if (k == Kind::Halves && n < 8192) s.v[1] = filled(16, [&](int i) { return n * 8 + uint32_t(i); });      // all there are
        s.x[0] = r();
        s.x[1] = r();
        s.x[2] = 16;                                                                             // 16 bytes before it and behind the longest transfer that nobody touches
        s.x[3] = n & 1 ? r.below(64) : r();
        for (uint8_t& byte : s.memory) byte = uint8_t(r());
        s.fpsr = n % 5 ? 0 : kSaturated;                                                         // it stays when it was there before
        out.states.push_back(s);
    }
    const bool from_singles_to_halves = k == Kind::Singles && bits(word, 16, 12) == 22 && bits(word, 21, 21) && bits(word, 11, 10) == 2;
    if (k == Kind::Integers) out.modes = {0};
    else out.modes = float_test::modes(k == Kind::Halves || from_singles_to_halves);
    return out;
}

}  // namespace vector_test
