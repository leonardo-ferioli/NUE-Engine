// An answer that is known, asked twice: of the model, by the word of the instruction, and of simd.h, by the text that the emitter writes for it.
#pragma once
#include "a64/vector/model.hpp"
#include "nue_legacy/arm/a64/run.hpp"
#include "nue_legacy/arm/a64/simd.h"
#include "nue_test.h"

namespace vector_test {

enum class Stops { No, Yes, Unsaid };                                       // QC. Unsaid: the source does not tell; the two have to agree
struct Operands { U128 d, n, m; };

constexpr U128 q(uint64_t low, uint64_t high = 0) { return U128(high) << 64 | low; }
constexpr U128 w4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return q(uint64_t(b) << 32 | a, uint64_t(d) << 32 | c); }          // four lanes, the first one first
constexpr uint32_t two(uint32_t word) { return word | 1 << 5; }              // n is v1, and m v2: the result is v0 always
constexpr uint32_t three(uint32_t word) { return word | 2 << 16 | 1 << 5; }

template <class F> void known(int line, uint32_t word, const Operands& of, U128 wanted, uint64_t fpcr, Stops stops, const F& function) {
    using namespace nue::legacy::arm;
    State s{};
    s.v[0] = of.d, s.v[1] = of.n, s.v[2] = of.m, s.fpcr = fpcr;
    const bool is = step(word, s);
    static A64Context c;
    a64_set_fpcr(c, fpcr);
    c.fpsr = 0;
    const U128 got = function(c, of.d, of.n, of.m);
    const bool stopped = c.fpsr & kSaturated, modelled = s.fpsr & kSaturated;
    a64_set_fpcr(c, 0);
    const bool model = is && s.v[0] == wanted && (stops == Stops::Unsaid || modelled == (stops == Stops::Yes)), header = got == wanted && stopped == modelled;
    CHECK(model);
    CHECK(header);
    if (model && header) return;
    const auto show = [](const char* what, U128 v, bool saturated) { std::printf("  %s %016llx_%016llx%s\n", what, static_cast<unsigned long long>(v >> 64), static_cast<unsigned long long>(v), saturated ? ", QC" : ""); };
    std::printf("  line %d, %08x%s\n", line, word, is ? "" : ": the model does not know it");
    show("to be ", wanted, stops == Stops::Yes);
    show("model ", s.v[0], modelled);
    show("simd.h", got, stopped);
}

// KNOWN(word, {d, n, m}, result, text), with D, N and M in the text for the registers.
#define KNOWN_ALL(word, operands, wanted, fpcr, stops, ...)                                                                                       \
    known(__LINE__, word, operands, wanted, fpcr, stops, []([[maybe_unused]] nue::legacy::arm::A64Context& c, [[maybe_unused]] U128 D, [[maybe_unused]] U128 N, [[maybe_unused]] U128 M) -> U128 { return __VA_ARGS__; })
#define KNOWN(word, operands, wanted, ...) KNOWN_ALL(word, operands, wanted, 0, Stops::No, __VA_ARGS__)
#define KNOWN_STOPS(word, operands, wanted, ...) KNOWN_ALL(word, operands, wanted, 0, Stops::Yes, __VA_ARGS__)

}  // namespace vector_test
