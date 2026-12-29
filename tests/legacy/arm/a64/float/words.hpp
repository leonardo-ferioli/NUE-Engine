// Every form of the scalar floating point instructions, a function of the guest each: the word and a ret, at kFirst and after it. Behind them functions of several words, in
// which the compiler sees where the numbers come from: constants, integers, the same operation twice.
#pragma once
#include <cstdint>
#include <vector>

namespace float_test {

inline constexpr uint32_t kFirst = 0x1000, kSequences = 0x4000, kHand = 0xC000, kRet = 0xD65F03C0;
inline constexpr double kSine[] = {-1.0 / 6, 1.0 / 120, -1.0 / 5040, 1.0 / 362880, -1.0 / 39916800, 1.0 / 6227020800};

struct Registers { uint32_t d = 0, n = 1, m = 2, a = 3; };                           // each other's, one and the same, and the last ones

inline std::vector<uint32_t> words() {
    std::vector<uint32_t> out;
    const auto add = [&out](uint32_t word) { out.push_back(word); };
    for (const uint32_t size : {0u, 1u}) {
        const uint32_t base = 0x1E200000 | size << 22;
        for (const Registers r : {Registers{}, Registers{1, 1, 1, 1}, Registers{3, 2, 3, 0}}) {
            for (const uint32_t op : {0, 1, 2, 3, 8, 9, 10, 11, 12, 14, 15}) add(base | 0x4000 | op << 15 | r.n << 5 | r.d);           // fmov fabs fneg fsqrt, frint n p m z a x i
            for (uint32_t op = 0; op < 9; ++op) add(base | 0x800 | r.m << 16 | op << 12 | r.n << 5 | r.d);                             // fmul fdiv fadd fsub fmax fmin fmaxnm fminnm fnmul
            for (uint32_t op = 0; op < 4; ++op) add(0x1F000000 | size << 22 | (op >> 1) << 21 | r.m << 16 | (op & 1) << 15 | r.a << 10 | r.n << 5 | r.d);
        }
        for (const uint32_t to : {0u, 1u, 3u}) if (to != size) add(base | 0x4000 | (4 | to) << 15 | 1 << 5);                           // fcvt
        add(0x1EE24000 | size << 15 | 1 << 5);                                                                                          // and from half
        for (const uint32_t op : {0u, 0x10u}) {
            add(base | 2 << 16 | 0x2000 | 1 << 5 | op);                                                                                 // fcmp, fcmpe
            add(base | 1 << 16 | 0x2000 | 1 << 5 | op);
            add(base | 0x2000 | 1 << 5 | op | 8);                                                                                       // with 0
            for (uint32_t cond = 0; cond < 16; ++cond) add(base | 2 << 16 | cond << 12 | 0x400 | 1 << 5 | op | ((cond * 7 + 5) & 15));  // fccmp, fccmpe
        }
        for (uint32_t cond = 0; cond < 16; ++cond) add(base | 2 << 16 | cond << 12 | 0xC00 | 1 << 5);                                   // fcsel
        for (const uint32_t value : {0x00u, 0x70u, 0xF8u, 0x40u, 0x3Fu, 0xBFu, 0x81u, 0x65u}) add(base | value << 13 | 0x1000);         // fmov of a number
        for (const uint32_t wide : {0u, 1u}) {
            const uint32_t joint = wide << 31 | base;
            for (const uint32_t op : {000u, 001u, 002u, 003u, 004u, 005u, 010u, 011u, 020u, 021u, 030u, 031u}) add(joint | op << 16 | 1 << 5);      // fcvt n a p m z, s and u; scvtf ucvtf
            for (const uint32_t behind : {1u, 8u, 16u, 31u, 32u, 33u, 52u, 63u, 64u})
                for (const uint32_t op : {002u, 003u, 030u, 031u}) if (behind <= (wide ? 64 : 32)) add((joint ^ 0x200000) | op << 16 | (64 - behind) << 10 | 1 << 5);        // fixed point
        }
    }
    for (const uint32_t word : {0x1E260000u, 0x1E270000u, 0x9E660000u, 0x9E670000u, 0x9EAE0000u, 0x9EAF0000u}) add(word | 1 << 5);      // fmov between the kinds of registers
    add(0x9E6703E0);                                                                                                                    // fmov d0, xzr
    return out;
}

// The same instruction with other registers: v0 to v3, x0 and x1.
template <class Random> uint32_t with_registers(uint32_t word, Random& r) {
    const auto put = [&word](uint32_t at, uint32_t number) { word = (word & ~(31u << at)) | number << at; };
    const bool three = (word & 0xFF000000) == 0x1F000000, integer = !three && (!(word & 0x200000) || !(word >> 10 & 63));
    const uint32_t op = word >> 16 & 7, group = word >> 10 & 3;
    if (integer) {
        const bool from = op == 2 || op == 3 || op == 7;
        put(0, r.below(from ? 4 : 2));
        put(5, r.below(from ? 2 : 4));
        return word;
    }
    const bool number = group == 0 && word >> 12 & 1, compares = group == 1 || (group == 0 && !number && word >> 13 & 1 && !(word >> 14 & 1));
    if (!number) put(5, r.below(4));
    if (!compares) put(0, r.below(4));
    if (three || group || (compares && !(word & 8))) put(16, r.below(4));
    if (three) put(10, r.below(4));
    return word;
}
template <class Random> std::vector<std::vector<uint32_t>> sequences() {
    std::vector<std::vector<uint32_t>> out = {
        {0x1E2E1001, 0x1E210800},                                                   // fmov s1, #1.0; fmul s0, s0, s1: a small number is still flushed
        {0x1E6E1001, 0x1E611800},                                                   // the same of a division, double
        {0x1E2703E1, 0x1E213800},                                                   // fmov s1, wzr; fsub s0, s0, s1
        {0x1E2703E1, 0x1E214021, 0x1E212800},                                       // the zero turned round, and added
        {0x9E6703E1, 0x1E614800},                                                   // fmov d1, xzr; fmax d0, d0, d1
        {0x9E6703E1, 0x1E614021, 0x1E614800},                                       // the same with -0
        {0x1E270000, 0x1E202008, 0x1E211C02},                                       // fmov s0, w0; fcmp s0, #0.0; fcsel s2, s0, s1, ne
        {0x1E612000, 0x1E614C02, 0x1E61BC03},                                       // fcmp d0, d1; fcsel d2, d0, d1, mi; fcsel d3, d0, d1, lt: a choice is no arithmetic
        {0x1E212010, 0x1E20CC22},                                                   // fcmpe s0, s1; fcsel s2, s1, s0, gt
        {0x1E2E1000, 0x1E211001, 0x1E211802, 0x1E211803},                           // 1.0 / 3.0, twice
        {0x1E622000, 0x1E624000, 0x1E22C001, 0x1E624022},                           // fcmp d0, d2; fcvt s0, d0; fcvt d1, s0; fcvt s2, d1
        {0x1E23C000, 0x1EE24001, 0x1E23C022},                                       // fcvt h0, s0; fcvt s1, h0; fcvt h2, s1
        {0x1E22C000, 0x1E624000},                                                   // a single through a double and back is flushed too
        {0x1F420C20, 0x1F428C21, 0x1F620C22, 0x1F628C23},                           // fmadd, fmsub, fnmadd, fnmsub of the same doubles
        {0x1E604000, 0x1E61C000, 0x1E60C001, 0x1E61C022},                           // fmov, fsqrt, fabs, fsqrt
    };
    const std::vector<uint32_t> all = words();
    Random r(20261228);
    for (int k = 0; k < 400; ++k) {
        std::vector<uint32_t> one(3 + r.below(8));
        for (uint32_t& word : one) word = with_registers(all[r.below(uint32_t(all.size()))], r);
        out.push_back(one);
    }
    return out;
}

}  // namespace float_test
