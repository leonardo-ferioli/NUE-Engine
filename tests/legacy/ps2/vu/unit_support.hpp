// A vector unit with memories of its own, and what the tests of the module do with it all the time.
#pragma once

#include "assembler.hpp"

#include "nue_legacy/ps2/vu/vu.hpp"
#include "nue_test.h"

#include <string>
#include <vector>

namespace vu_test {

using nue::legacy::mips::Vec4;
using nue::legacy::ps2::VectorUnit;
using nue::legacy::ps2::VuRegisters;

inline Vec4 bits(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return Vec4{.u32 = {a, b, c, d}}; }
inline Vec4 same(uint32_t v) { return bits(v, v, v, v); }
inline Vec4 floats(float a, float b, float c, float d) { return Vec4{.f32 = {a, b, c, d}}; }
inline bool equal(const Vec4& a, const Vec4& b) { return std::memcmp(&a, &b, 16) == 0; }

inline constexpr uint32_t kMinus8 = 0xC1000000, kMinus1 = 0xBF800000, kHalf = 0x3F000000, kQuarter = 0x3E800000, kOne = 0x3F800000, kTwo = 0x40000000, kFour = 0x40800000, kEight = 0x41000000, k64 = 0x42800000,
                          kLargest = 0x7FFFFFFF, kLowest = 0xFFFFFFFF;

// A failure says which line of which test it was, and what was there
inline void expect_vector(const Vec4& got, const Vec4& wanted, const std::string& what, int line) {
    ++nue_test::checks();
    if (equal(got, wanted)) return;
    ++nue_test::failures();
    std::printf("  FAIL line %d, %s: %08x %08x %08x %08x, not %08x %08x %08x %08x\n", line, what.c_str(), got.u32[0], got.u32[1], got.u32[2], got.u32[3], wanted.u32[0], wanted.u32[1], wanted.u32[2], wanted.u32[3]);
}
inline void expect_number(uint64_t got, uint64_t wanted, const std::string& what, int line) {
    ++nue_test::checks();
    if (got == wanted) return;
    ++nue_test::failures();
    std::printf("  FAIL line %d, %s: %llx, not %llx\n", line, what.c_str(), static_cast<unsigned long long>(got), static_cast<unsigned long long>(wanted));
}
#define EXPECT_VECTOR(got, wanted, what) vu_test::expect_vector((got), (wanted), (what), __LINE__)
#define EXPECT(got, wanted, what) vu_test::expect_number(uint64_t(got), uint64_t(wanted), (what), __LINE__)

struct Unit {
    std::vector<uint8_t> code, data;
    VectorUnit vu;
    uint32_t cycles = 0;                                         // of the last run

    explicit Unit(unsigned number = 1) : code(number ? 0x4000 : 0x1000), data(number ? 0x4000 : 0x1000), vu(number, code, data) {}

    void load(Program& p, uint32_t at = 0) {
        const std::vector<uint32_t>& words = p.words();
        if (at + words.size() * 4 > code.size()) { std::printf("a program of %zu pairs does not fit at %04X\n", words.size() / 2, at); std::exit(1); }
        std::memcpy(code.data() + at, words.data(), words.size() * 4);
        vu.code_changed(at, uint32_t(words.size() * 4));
    }
    uint32_t run(Program& p, uint32_t at = 0) {
        load(p, at);
        return cycles = vu.run(at, 1u << 16);
    }

    Vec4& vf(unsigned n) { return vu.registers.vf[n]; }
    uint16_t& vi(unsigned n) { return vu.registers.vi[n]; }
    Vec4 quad(uint32_t quadword) const {
        Vec4 v;
        std::memcpy(&v, data.data() + quadword * 16, 16);
        return v;
    }
    void set_quad(uint32_t quadword, const Vec4& v) { std::memcpy(data.data() + quadword * 16, &v, 16); }
};

}  // namespace vu_test
