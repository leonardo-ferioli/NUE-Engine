// Answers that are not of our own model. The first ones are of Dynarmic's tests (azahar-emu/dynarmic a466015, 0BSD, src/legacy/arm/third_party/dynarmic/LICENSE.txt): tests/fp/FPToFixed.cpp,
// tests/A64/fp_min_max.cpp and the scalar cases of tests/A64/a64.cpp. The others were worked out by hand from the pseudocode of ARM's manual.
#pragma once
#include "a64/float/model.hpp"

#include <vector>

namespace float_test {

// The operands are in v1, v2, v3, an integer in x1; the result is in v0 or x0, or in the flags. FPSR: ~0 where the source does not say.
struct Known { uint32_t word; uint64_t n, m, a, fpcr, result; uint32_t status = ~0u; };

// Where the result of such a word is.
inline uint64_t result_of(uint32_t word, const State& s) {
    if ((word & 0xFF000000) == 0x1F000000) return uint64_t(s.v[0]);
    if (!(word & 0x200000) || !(word >> 10 & 63)) return (word >> 17 & 3) == 1 ? uint64_t(s.v[0]) : s.x[0];                                               // 2 and 3: from an integer
    return (word >> 10 & 7) == 0 && word >> 13 & 1 && !(word >> 14 & 1) ? s.nzcv : uint64_t(s.v[0]);
}

inline constexpr uint32_t kSingle = 0, kDouble = 1u << 22;
constexpr uint32_t one(uint32_t size, uint32_t op) { return 0x1E204000 | size | op << 15 | 1 << 5; }
constexpr uint32_t two(uint32_t size, uint32_t op) { return 0x1E200800 | size | 2 << 16 | op << 12 | 1 << 5; }
constexpr uint32_t three(uint32_t size, uint32_t op) { return 0x1F000000 | size | (op >> 1) << 21 | 2 << 16 | (op & 1) << 15 | 3 << 10 | 1 << 5; }
constexpr uint32_t integer(uint32_t wide, uint32_t size, uint32_t op) { return wide << 31 | 0x1E200000 | size | op << 16 | 1 << 5; }                      // op: rounding and kind, as the word has them
constexpr uint32_t fixed(uint32_t wide, uint32_t size, uint32_t op, uint32_t behind) { return wide << 31 | 0x1E000000 | size | op << 16 | (64 - behind) << 10 | 1 << 5; }
inline constexpr uint32_t kFmul = 0, kFdiv = 1, kFadd = 2, kFsub = 3, kFmax = 4, kFmin = 5, kFmaxnm = 6, kFminnm = 7, kFnmul = 8, kFmadd = 0, kFmsub = 1, kFnmadd = 2, kFnmsub = 3, kFsqrt = 3;
inline constexpr uint32_t kFcvtS = 4, kFcvtD = 5, kFcvtH = 7, kSFromH = 0x1EE24020, kDFromH = 0x1EE2C020;
inline constexpr uint32_t kFrintn = 8, kFrintp = 9, kFrintm = 10, kFrintz = 11, kFrinta = 12, kFrintx = 14, kFrinti = 15;
inline constexpr uint32_t kNs = 000, kNu = 001, kSigned = 002, kUnsigned = 003, kAs = 004, kPs = 010, kMs = 020, kZs = 030, kZu = 031;
inline constexpr uint32_t kFcmp = 0x1E222020, kFcmpe = 0x1E222030;
inline constexpr uint64_t kUp = 1u << 22, kDown = 2u << 22, kZero = 3u << 22, kFz = 1u << 24, kDn = 1u << 25, kAhp = 1u << 26;

inline std::vector<Known> known() {
    std::vector<Known> out = {
        // ---- FPToFixed.cpp
        {integer(1, kSingle, kNs), 0x447A0000, 0, 0, 0, 0x3E8, 0x00},
        {integer(0, kSingle, kNs), 0xC47A0000, 0, 0, 0, 0xFFFFFC18, 0x00},
        {integer(1, kSingle, kNs), 0x4479E000, 0, 0, 0, 0x3E8, 0x10},
        {integer(0, kSingle, kNs), 0x50800000, 0, 0, 0, 0x7FFFFFFF, 0x01},
        {integer(0, kSingle, kNs), 0xD0800000, 0, 0, 0, 0x80000000, 0x01},
        {integer(0, kSingle, kNs), 0xCF000000, 0, 0, 0, 0x80000000, 0x00},
        {integer(1, kSingle, kNs), 0x80002B94, 0, 0, 0, 0, 0x10},
        {integer(1, kSingle, kNs), 0x80636D24, 0, 0, 0, 0, 0x10},
        {integer(0, kDouble, kNs), 0x41DFFFFFFFFFFFFE, 0, 0, 0, 0x7FFFFFFF},
        {integer(0, kDouble, kPs), 0x41DFFFFFFFFFFFFE, 0, 0, 0, 0x7FFFFFFF},
        {integer(0, kDouble, kMs), 0x41DFFFFFFFFFFFFE, 0, 0, 0, 0x7FFFFFFF},
        {integer(0, kDouble, kZs), 0x41DFFFFFFFFFFFFE, 0, 0, 0, 0x7FFFFFFF},
        {integer(0, kDouble, kAs), 0x41DFFFFFFFFFFFFE, 0, 0, 0, 0x7FFFFFFF},
        // ---- a64.cpp: FNMSUB 1, FNMSUB 2, FMADD, FMADD (0x80800000)
        {three(kDouble, kFnmsub), 0xE73A51346164BD6C, 0xBF8000007FFFFFFF, 0, 0, 0x66CA513533EE6076},
        {three(kSingle, kFnmsub), 0x01398437, 0x3EAAAAAB, 0x007FFFFF, 0x00400000, 0x80045284},
        {three(kDouble, kFmadd), 0x8000007600800000, 0xFF984A3700000000, 0x3F000000FF7FFFFF, 0x00400000, 0x3F059921BF0DBFFF},
        {three(kSingle, kFmadd), 0x00800000, 0x0BA98D27, 0x80800000, 0x01000000, 0x80000000},

        // ---- NaN: the first operand that signals, or else the first that is one. No operation of x64 chooses like that
        {two(kSingle, kFadd), 0x7F800001, 0x7FC00002, 0, 0, 0x7FC00001, 0x01},
        {two(kSingle, kFadd), 0x7FC00005, 0xFF800002, 0, 0, 0xFFC00002, 0x01},
        {two(kSingle, kFadd), 0x7FC00005, 0xFFC00002, 0, 0, 0x7FC00005, 0x00},
        {two(kSingle, kFadd), 0x3F800000, 0xFFC00002, 0, 0, 0xFFC00002, 0x00},
        {two(kSingle, kFadd), 0x7FC00005, 0xFF800002, 0, kDn, 0x7FC00000, 0x01},
        {two(kDouble, kFsub), 0x3FF0000000000000, 0x7FF0000000000001, 0, 0, 0x7FF8000000000001, 0x01},
        {two(kSingle, kFmul), 0x00000000, 0x7F800000, 0, 0, 0x7FC00000, 0x01},                         // x64 has 0xFFC00000
        {two(kSingle, kFsub), 0x7F800000, 0x7F800000, 0, 0, 0x7FC00000, 0x01},
        {two(kSingle, kFdiv), 0x80000000, 0x00000000, 0, 0, 0x7FC00000, 0x01},
        {two(kSingle, kFnmul), 0x7F800001, 0x3F800000, 0, 0, 0xFFC00001, 0x01},                        // turned round afterwards, a NaN too
        {two(kSingle, kFnmul), 0x00000000, 0x7F800000, 0, 0, 0xFFC00000, 0x01},
        {one(kDouble, kFsqrt), 0xBFF0000000000000, 0, 0, 0, 0x7FF8000000000000, 0x01},
        {one(kDouble, kFsqrt), 0xFFF0000000000003, 0, 0, 0, 0xFFF8000000000003, 0x01},
        {three(kSingle, kFmadd), 0x7FC00001, 0x7FC00002, 0x7FC00003, 0, 0x7FC00003, 0x00},             // the addend counts as the first
        {three(kSingle, kFmadd), 0x7FC00001, 0x7F800002, 0x7FC00003, 0, 0x7FC00002, 0x01},
        {three(kSingle, kFmadd), 0x7F800000, 0x00000000, 0x7FC00003, 0, 0x7FC00000, 0x01},             // infinity times 0 is an invalid operation, whatever is added
        {three(kSingle, kFmadd), 0x7F800000, 0x00000000, 0x7F800003, 0, 0x7FC00003, 0x01},
        {three(kSingle, kFnmadd), 0x3F800000, 0x3F800000, 0x7FC00007, 0, 0xFFC00007, 0x00},            // the signs are turned first
        {three(kSingle, kFmsub), 0x7FC00001, 0x3F800000, 0x3F800000, 0, 0xFFC00001, 0x00},
        {three(kSingle, kFnmsub), 0x7F800000, 0x3F800000, 0x7F800000, 0, 0x7FC00000, 0x01},
        // ---- zeros
        {two(kSingle, kFsub), 0x3F800000, 0x3F800000, 0, 0, 0x00000000, 0x00},
        {two(kSingle, kFsub), 0x3F800000, 0x3F800000, 0, kDown, 0x80000000, 0x00},
        {two(kSingle, kFadd), 0x80000000, 0x80000000, 0, 0, 0x80000000, 0x00},
        {two(kSingle, kFadd), 0x80000000, 0x00000000, 0, 0, 0x00000000, 0x00},
        {two(kSingle, kFadd), 0x80000000, 0x00000000, 0, kDown, 0x80000000, 0x00},
        {one(kSingle, kFsqrt), 0x80000000, 0, 0, 0, 0x80000000, 0x00},
        {three(kSingle, kFmadd), 0x3F800000, 0x80000000, 0x80000000, 0, 0x80000000, 0x00},
        {three(kSingle, kFnmsub), 0x3F800000, 0x3F800000, 0x3F800000, 0, 0x00000000, 0x00},
        {two(kSingle, kFdiv), 0xBF800000, 0x00000000, 0, 0, 0xFF800000, 0x02},
        {two(kSingle, kFdiv), 0x7F800000, 0x00000000, 0, 0, 0x7F800000, 0x00},
        // ---- numbers too small to be normal. (1 - 2^-24) * 2^-126 is rounded up to the smallest normal number, but it was too small before that
        {two(kSingle, kFmul), 0x3F7FFFFF, 0x00800000, 0, 0, 0x00800000, 0x18},
        {two(kSingle, kFmul), 0x3F7FFFFF, 0x00800000, 0, kFz, 0x00000000, 0x08},
        {two(kSingle, kFmul), 0xBF7FFFFF, 0x00800000, 0, kFz, 0x80000000, 0x08},
        {two(kSingle, kFmul), 0x3F000000, 0x00800000, 0, 0, 0x00400000, 0x00},                         // exact: no underflow
        {two(kSingle, kFmul), 0x00000001, 0x7F000000, 0, kFz, 0x00000000, 0x80},
        {two(kSingle, kFadd), 0x00000001, 0x80000001, 0, kFz, 0x00000000, 0x80},
        {two(kSingle, kFadd), 0x00800001, 0x80800000, 0, 0, 0x00000001, 0x00},
        {two(kSingle, kFadd), 0x00800001, 0x80800000, 0, kFz, 0x00000000, 0x08},
        {two(kSingle, kFmaxnm), 0x80000001, 0x80000000, 0, kFz, 0x80000000, 0x80},
        {two(kSingle, kFmax), 0x00000001, 0x80000000, 0, 0, 0x00000001, 0x00},
        // ---- the largest numbers, and the four directions
        {two(kSingle, kFadd), 0x7F7FFFFF, 0x7F7FFFFF, 0, 0, 0x7F800000, 0x14},
        {two(kSingle, kFadd), 0x7F7FFFFF, 0x7F7FFFFF, 0, kDown, 0x7F7FFFFF, 0x14},
        {two(kSingle, kFadd), 0xFF7FFFFF, 0xFF7FFFFF, 0, kUp, 0xFF7FFFFF, 0x14},
        {two(kSingle, kFadd), 0xFF7FFFFF, 0xFF7FFFFF, 0, kDown, 0xFF800000, 0x14},
        {two(kSingle, kFdiv), 0x3F800000, 0x40400000, 0, 0, 0x3EAAAAAB, 0x10},
        {two(kSingle, kFdiv), 0x3F800000, 0x40400000, 0, kDown, 0x3EAAAAAA, 0x10},
        {two(kSingle, kFdiv), 0xBF800000, 0x40400000, 0, kUp, 0xBEAAAAAA, 0x10},
        {two(kSingle, kFdiv), 0xBF800000, 0x40400000, 0, kZero, 0xBEAAAAAA, 0x10},
        {two(kSingle, kFnmul), 0x3F800001, 0x3F800001, 0, kUp, 0xBF800003, 0x10},                      // rounded up, then turned round
        {one(kDouble, kFsqrt), 0x4000000000000000, 0, 0, 0, 0x3FF6A09E667F3BCD, 0x10},
        {one(kDouble, kFsqrt), 0x4000000000000000, 0, 0, kDown, 0x3FF6A09E667F3BCC, 0x10},
        // ---- rounded once: (1 + e)(1 - e) - 1 is -e * e, and nothing is left of it when the product is rounded first
        {three(kSingle, kFnmsub), 0x3F800001, 0x3F7FFFFE, 0x3F800000, 0, 0xA8800000, 0x00},
        {three(kDouble, kFnmsub), 0x3FF0000000000001, 0x3FEFFFFFFFFFFFFE, 0x3FF0000000000000, 0, 0xB970000000000000, 0x00},
        {three(kDouble, kFmsub), 0x3FF0000000000001, 0x3FEFFFFFFFFFFFFE, 0x3FF0000000000000, 0, 0x3970000000000000, 0x00},
        // ---- halves
        {one(kSingle, kFcvtH), 0x477FEFFF, 0, 0, 0, 0x7BFF, 0x10},                                     // 65519.996: the largest half
        {one(kSingle, kFcvtH), 0x477FF000, 0, 0, 0, 0x7C00, 0x14},                                     // 65520
        {one(kSingle, kFcvtH), 0x477FF000, 0, 0, kZero, 0x7BFF, 0x10},                                 // cut off, it is within: no overflow
        {one(kSingle, kFcvtH), 0x33000000, 0, 0, 0, 0x0000, 0x18},                                     // 2^-25, between 0 and the smallest half
        {one(kSingle, kFcvtH), 0x33000001, 0, 0, 0, 0x0001, 0x18},
        {one(kSingle, kFcvtH), 0xB3000000, 0, 0, kDown, 0x8001, 0x18},
        {one(kSingle, kFcvtH), 0x33800000, 0, 0, kFz, 0x0001, 0x00},                                   // small halves are not flushed
        {one(kSingle, kFcvtH), 0xFF800001, 0, 0, 0, 0xFE00, 0x01},
        {one(kSingle, kFcvtH), 0x7FFFFFFF, 0, 0, 0, 0x7FFF, 0x00},
        {one(kDouble, kFcvtH), 0x3FF0020000000001, 0, 0, 0, 0x3C01, 0x10},                             // a single between them would lose the last bit and give 0x3C00
        {one(kSingle, kFcvtH), 0x7F800000, 0, 0, kAhp, 0x7FFF, 0x01},                                  // the other format has no infinities and no NaN
        {one(kSingle, kFcvtH), 0xFFC00000, 0, 0, kAhp, 0x8000, 0x01},
        {one(kSingle, kFcvtH), 0x47800000, 0, 0, kAhp, 0x7C00, 0x00},
        {one(kSingle, kFcvtH), 0x48000000, 0, 0, kAhp, 0x7FFF, 0x01},
        {kSFromH, 0x7C00, 0, 0, 0, 0x7F800000, 0x00},
        {kSFromH, 0x7C00, 0, 0, kAhp, 0x47800000, 0x00},
        {kSFromH, 0xFC01, 0, 0, 0, 0xFFC02000, 0x01},
        {kSFromH, 0xFC01, 0, 0, kDn, 0x7FC00000, 0x01},
        {kSFromH, 0x0001, 0, 0, kFz, 0x33800000, 0x00},
        {kDFromH, 0x83FF, 0, 0, 0, 0xBF0FF80000000000, 0x00},
        // ---- single and double
        {one(kSingle, kFcvtD), 0x00000001, 0, 0, 0, 0x36A0000000000000, 0x00},
        {one(kSingle, kFcvtD), 0x80000001, 0, 0, kFz, 0x8000000000000000, 0x80},
        {one(kSingle, kFcvtD), 0xFF812345, 0, 0, 0, 0xFFF82468A0000000, 0x01},
        {one(kDouble, kFcvtS), 0x7FF0000020000000, 0, 0, 0, 0x7FC00001, 0x01},
        {one(kDouble, kFcvtS), 0x380FFFFFFFFFFFFF, 0, 0, 0, 0x00800000, 0x18},                         // rounded up to the smallest normal single
        {one(kDouble, kFcvtS), 0x380FFFFFFFFFFFFF, 0, 0, kFz, 0x00000000, 0x08},
        {one(kDouble, kFcvtS), 0x47EFFFFFF0000000, 0, 0, 0, 0x7F800000, 0x14},
        {one(kDouble, kFcvtS), 0x47EFFFFFEFFFFFFF, 0, 0, 0, 0x7F7FFFFF, 0x10},
        // ---- to integers: the ends of the range, halves in each direction, NaN
        {integer(0, kSingle, kZs), 0x4EFFFFFF, 0, 0, 0, 0x7FFFFF80, 0x00},
        {integer(0, kSingle, kZs), 0x4F000000, 0, 0, 0, 0x7FFFFFFF, 0x01},
        {integer(0, kSingle, kZs), 0xCF000001, 0, 0, 0, 0x80000000, 0x01},
        {integer(0, kSingle, kZs), 0x7FC00000, 0, 0, 0, 0, 0x01},
        {integer(1, kSingle, kZs), 0xFF800000, 0, 0, 0, 0x8000000000000000, 0x01},
        {integer(0, kDouble, kZs), 0xC1E00000001FFFFF, 0, 0, 0, 0x80000000, 0x10},                     // -2147483648.99: within
        {integer(0, kDouble, kZs), 0xC1E0000000200000, 0, 0, 0, 0x80000000, 0x01},                     // -2147483649
        {integer(0, kDouble, kZu), 0x41EFFFFFFFFFFFFF, 0, 0, 0, 0xFFFFFFFF, 0x10},
        {integer(0, kDouble, kZu), 0x41F0000000000000, 0, 0, 0, 0xFFFFFFFF, 0x01},
        {integer(0, kSingle, kZu), 0xBF000000, 0, 0, 0, 0, 0x10},                                      // -0.5 is 0
        {integer(0, kSingle, kZu), 0xBF800000, 0, 0, 0, 0, 0x01},                                      // -1 is out of range
        {integer(1, kDouble, kZu), 0x43F0000000000000, 0, 0, 0, 0xFFFFFFFFFFFFFFFF, 0x01},
        {integer(1, kDouble, kZu), 0x43EFFFFFFFFFFFFF, 0, 0, 0, 0xFFFFFFFFFFFFF800, 0x00},
        {integer(1, kDouble, kNs), 0x4004000000000000, 0, 0, 0, 2, 0x10},                              // 2.5
        {integer(1, kDouble, kAs), 0x4004000000000000, 0, 0, 0, 3, 0x10},
        {integer(0, kDouble, kAs), 0xC004000000000000, 0, 0, 0, 0xFFFFFFFD, 0x10},
        {integer(0, kSingle, kAs), 0x3EFFFFFF, 0, 0, 0, 0, 0x10},                                      // 0.49999997: adding a half and cutting off gives 1
        {integer(0, kDouble, kMs), 0xBFE0000000000000, 0, 0, 0, 0xFFFFFFFF, 0x10},
        {integer(0, kDouble, kPs), 0xBFE0000000000000, 0, 0, 0, 0, 0x10},
        {integer(0, kSingle, kPs), 0x00000001, 0, 0, 0, 1, 0x10},
        {integer(0, kSingle, kPs), 0x00000001, 0, 0, kFz, 0, 0x80},
        {fixed(0, kDouble, kZs, 16), 0x3FF8000000000000, 0, 0, 0, 0x18000, 0x00},
        {fixed(0, kSingle, kZs, 16), 0x47000000, 0, 0, 0, 0x7FFFFFFF, 0x01},                           // 32768
        {fixed(1, kDouble, kZu, 64), 0x3FE0000000000000, 0, 0, 0, 0x8000000000000000, 0x00},
        // ---- from integers (x1)
        {integer(0, kSingle, kSigned), 16777217, 0, 0, 0, 0x4B800000, 0x10},
        {integer(0, kSingle, kSigned), 16777217, 0, 0, kUp, 0x4B800001, 0x10},
        {integer(0, kSingle, kSigned), 0x80000000, 0, 0, 0, 0xCF000000, 0x00},
        {integer(0, kSingle, kUnsigned), 0xFFFFFFFF80000000, 0, 0, 0, 0x4F000000, 0x00},               // the upper half does not count
        {integer(1, kSingle, kUnsigned), 0xFFFFFFFFFFFFFFFF, 0, 0, 0, 0x5F800000, 0x10},
        {integer(1, kSingle, kUnsigned), 0xFFFFFFFFFFFFFFFF, 0, 0, kZero, 0x5F7FFFFF, 0x10},
        {integer(1, kDouble, kUnsigned), 0x8000000000000401, 0, 0, 0, 0x43E0000000000001, 0x10},       // by way of half the number, the last bit is lost and it becomes 2^63
        {integer(0, kDouble, kSigned), 0, 0, 0, kDown, 0, 0x00},
        {fixed(0, kSingle, kSigned, 16), 0xFFFF8000, 0, 0, 0, 0xBF000000, 0x00},
        // ---- to whole numbers
        {one(kSingle, kFrinta), 0x40200000, 0, 0, 0, 0x40400000, 0x00},                                // 2.5
        {one(kSingle, kFrintn), 0x40200000, 0, 0, 0, 0x40000000, 0x00},
        {one(kSingle, kFrintx), 0x40200000, 0, 0, kUp, 0x40400000, 0x10},
        {one(kSingle, kFrinti), 0x40200000, 0, 0, kDown, 0x40000000, 0x00},
        {one(kSingle, kFrintn), 0xBE99999A, 0, 0, 0, 0x80000000, 0x00},                                // -0.3
        {one(kSingle, kFrintp), 0xBF666666, 0, 0, 0, 0x80000000, 0x00},
        {one(kSingle, kFrintm), 0x80000001, 0, 0, 0, 0xBF800000, 0x00},
        {one(kSingle, kFrintm), 0x80000001, 0, 0, kFz, 0x80000000, 0x80},
        {one(kSingle, kFrintz), 0x4B7FFFFF, 0, 0, 0, 0x4B7FFFFF, 0x00},
        {one(kDouble, kFrintz), 0x7FF0000000000001, 0, 0, 0, 0x7FF8000000000001, 0x01},
        // ---- comparisons: the four flags. Less 1000, equal 0110, greater 0010, unordered 0011
        {kFcmp, 0x00000000, 0x80000000, 0, 0, 6, 0x00},
        {kFcmp, 0xBF800000, 0x00000001, 0, 0, 8, 0x00},
        {kFcmp, 0x00000001, 0x00000000, 0, 0, 2, 0x00},
        {kFcmp, 0x00000001, 0x80000000, 0, kFz, 6, 0x80},
        {kFcmp, 0x7FC00000, 0x3F800000, 0, 0, 3, 0x00},
        {kFcmpe, 0x7FC00000, 0x3F800000, 0, 0, 3, 0x01},
        {kFcmp, 0x3F800000, 0x7F800001, 0, 0, 3, 0x01},
    };

    // ---- fp_min_max.cpp: a, b, then fmax, fmaxnm, fmin, fminnm, for both orders of a and b in the first list
    struct Four { uint32_t a, b, max, maxnm, min, minnm; };
    static constexpr Four both[] = {
        {0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000, 0x00000000}, {0x80000000, 0x80000000, 0x80000000, 0x80000000, 0x80000000, 0x80000000},
        {0x3F800000, 0x3F800000, 0x3F800000, 0x3F800000, 0x3F800000, 0x3F800000}, {0xBF800000, 0xBF800000, 0xBF800000, 0xBF800000, 0xBF800000, 0xBF800000},
        {0x7F800000, 0x7F800000, 0x7F800000, 0x7F800000, 0x7F800000, 0x7F800000}, {0xFF800000, 0xFF800000, 0xFF800000, 0xFF800000, 0xFF800000, 0xFF800000},
        {0x7FC00041, 0x7FC00041, 0x7FC00041, 0x7FC00041, 0x7FC00041, 0x7FC00041}, {0x7F800042, 0x7F800042, 0x7FC00042, 0x7FC00042, 0x7FC00042, 0x7FC00042},
        {0x00000000, 0x80000000, 0x00000000, 0x00000000, 0x80000000, 0x80000000}, {0x3F800000, 0xBF800000, 0x3F800000, 0x3F800000, 0xBF800000, 0xBF800000},
        {0x3F800000, 0x7F800000, 0x7F800000, 0x7F800000, 0x3F800000, 0x3F800000}, {0x3F800000, 0xFF800000, 0x3F800000, 0x3F800000, 0xFF800000, 0xFF800000},
        {0x7F800000, 0xFF800000, 0x7F800000, 0x7F800000, 0xFF800000, 0xFF800000}, {0x3F800000, 0x7FC00041, 0x7FC00041, 0x3F800000, 0x7FC00041, 0x3F800000},
        {0x3F800000, 0x7F800042, 0x7FC00042, 0x7FC00042, 0x7FC00042, 0x7FC00042}, {0x7F800000, 0x7FC00041, 0x7FC00041, 0x7F800000, 0x7FC00041, 0x7F800000},
        {0x7F800000, 0x7F800042, 0x7FC00042, 0x7FC00042, 0x7FC00042, 0x7FC00042}, {0x7FC00041, 0x7F800042, 0x7FC00042, 0x7FC00042, 0x7FC00042, 0x7FC00042},
        {0xFFA57454, 0xE343A6B3, 0xFFE57454, 0xFFE57454, 0xFFE57454, 0xFFE57454},
    };
    static constexpr Four as_written[] = {{0x7FC00041, 0x7FC00043, 0x7FC00041, 0x7FC00041, 0x7FC00041, 0x7FC00041}, {0x7F800042, 0x7F800044, 0x7FC00042, 0x7FC00042, 0x7FC00042, 0x7FC00042}};
    const auto add = [&out](const Four& f, uint32_t a, uint32_t b) {
        const uint32_t results[] = {f.max, f.min, f.maxnm, f.minnm};                                               // in the order of the words
        for (const uint64_t fpcr : {uint64_t(0), kFz, kDn, kFz | kDn}) for (uint32_t k = 0; k < 4; ++k) {
            const bool nan = (results[k] & 0x7FFFFFFF) > 0x7F800000;
            out.push_back({two(kSingle, kFmax + k), a, b, 0, fpcr, nan && (fpcr & kDn) ? 0x7FC00000 : results[k]});
        }
    };
    for (const Four& f : both) add(f, f.a, f.b), add(f, f.b, f.a);
    for (const Four& f : as_written) add(f, f.a, f.b);
    return out;
}

}  // namespace float_test
