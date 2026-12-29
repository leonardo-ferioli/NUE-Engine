#include "xc/des.hpp"

#include <array>
#include <bit>

namespace nue::legacy::xbox::system::xc {
namespace {

// The standard's tables, whose bits count from 1 at the top.
constexpr uint8_t kBoxes[8][64] = {
    {14, 4, 13, 1, 2, 15, 11, 8, 3, 10, 6, 12, 5, 9, 0, 7, 0, 15, 7, 4, 14, 2, 13, 1, 10, 6, 12, 11, 9, 5, 3, 8,
     4, 1, 14, 8, 13, 6, 2, 11, 15, 12, 9, 7, 3, 10, 5, 0, 15, 12, 8, 2, 4, 9, 1, 7, 5, 11, 3, 14, 10, 0, 6, 13},
    {15, 1, 8, 14, 6, 11, 3, 4, 9, 7, 2, 13, 12, 0, 5, 10, 3, 13, 4, 7, 15, 2, 8, 14, 12, 0, 1, 10, 6, 9, 11, 5,
     0, 14, 7, 11, 10, 4, 13, 1, 5, 8, 12, 6, 9, 3, 2, 15, 13, 8, 10, 1, 3, 15, 4, 2, 11, 6, 7, 12, 0, 5, 14, 9},
    {10, 0, 9, 14, 6, 3, 15, 5, 1, 13, 12, 7, 11, 4, 2, 8, 13, 7, 0, 9, 3, 4, 6, 10, 2, 8, 5, 14, 12, 11, 15, 1,
     13, 6, 4, 9, 8, 15, 3, 0, 11, 1, 2, 12, 5, 10, 14, 7, 1, 10, 13, 0, 6, 9, 8, 7, 4, 15, 14, 3, 11, 5, 2, 12},
    {7, 13, 14, 3, 0, 6, 9, 10, 1, 2, 8, 5, 11, 12, 4, 15, 13, 8, 11, 5, 6, 15, 0, 3, 4, 7, 2, 12, 1, 10, 14, 9,
     10, 6, 9, 0, 12, 11, 7, 13, 15, 1, 3, 14, 5, 2, 8, 4, 3, 15, 0, 6, 10, 1, 13, 8, 9, 4, 5, 11, 12, 7, 2, 14},
    {2, 12, 4, 1, 7, 10, 11, 6, 8, 5, 3, 15, 13, 0, 14, 9, 14, 11, 2, 12, 4, 7, 13, 1, 5, 0, 15, 10, 3, 9, 8, 6,
     4, 2, 1, 11, 10, 13, 7, 8, 15, 9, 12, 5, 6, 3, 0, 14, 11, 8, 12, 7, 1, 14, 2, 13, 6, 15, 0, 9, 10, 4, 5, 3},
    {12, 1, 10, 15, 9, 2, 6, 8, 0, 13, 3, 4, 14, 7, 5, 11, 10, 15, 4, 2, 7, 12, 9, 5, 6, 1, 13, 14, 0, 11, 3, 8,
     9, 14, 15, 5, 2, 8, 12, 3, 7, 0, 4, 10, 1, 13, 11, 6, 4, 3, 2, 12, 9, 5, 15, 10, 11, 14, 1, 7, 6, 0, 8, 13},
    {4, 11, 2, 14, 15, 0, 8, 13, 3, 12, 9, 7, 5, 10, 6, 1, 13, 0, 11, 7, 4, 9, 1, 10, 14, 3, 5, 12, 2, 15, 8, 6,
     1, 4, 11, 13, 12, 3, 7, 14, 10, 15, 6, 8, 0, 5, 9, 2, 6, 11, 13, 8, 1, 4, 10, 7, 9, 5, 0, 15, 14, 2, 3, 12},
    {13, 2, 8, 4, 6, 15, 11, 1, 10, 9, 3, 14, 5, 0, 12, 7, 1, 15, 13, 8, 10, 3, 7, 4, 12, 5, 6, 11, 0, 14, 9, 2,
     7, 11, 4, 1, 9, 12, 14, 2, 0, 6, 10, 13, 15, 3, 5, 8, 2, 1, 14, 7, 4, 10, 8, 13, 15, 12, 9, 0, 3, 5, 6, 11},
};
constexpr uint8_t kP[32] = {16, 7, 20, 21, 29, 12, 28, 17, 1, 15, 23, 26, 5, 18, 31, 10, 2, 8, 24, 14, 32, 27, 3, 9, 19, 13, 30, 6, 22, 11, 4, 25};
constexpr uint8_t kPc1[56] = {57, 49, 41, 33, 25, 17, 9, 1, 58, 50, 42, 34, 26, 18, 10, 2, 59, 51, 43, 35, 27, 19, 11, 3, 60, 52, 44, 36,
                              63, 55, 47, 39, 31, 23, 15, 7, 62, 54, 46, 38, 30, 22, 14, 6, 61, 53, 45, 37, 29, 21, 13, 5, 28, 20, 12, 4};
constexpr uint8_t kPc2[48] = {14, 17, 11, 24, 1, 5, 3, 28, 15, 6, 21, 10, 23, 19, 12, 4, 26, 8, 16, 7, 27, 20, 13, 2,
                              41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32};

// The two halves of a block are kept with their bits in the other order and turned by 3. The expansion E is then nothing but shifts: the bits for S1 are 2 to 7, for S3 10 to
// 15, and after a turn by 4 those for S2, S4... are at the same places. The layout of the key's table comes from there.
constexpr uint32_t reversed(uint32_t v) {
    v = (v >> 1 & 0x55555555) | (v & 0x55555555) << 1;
    v = (v >> 2 & 0x33333333) | (v & 0x33333333) << 2;
    v = (v >> 4 & 0x0F0F0F0F) | (v & 0x0F0F0F0F) << 4;
    v = (v >> 8 & 0x00FF00FF) | (v & 0x00FF00FF) << 8;
    return v >> 16 | v << 16;
}
constexpr uint32_t turned(uint32_t standard) { return std::rotl(reversed(standard), 3); }
constexpr uint32_t standard(uint32_t turned) { return reversed(std::rotr(turned, 3)); }

// What a box and the permutation P behind it add to a half, by the box's six bits.
constexpr auto kSp = [] {
    std::array<std::array<uint32_t, 64>, 8> out{};
    for (uint32_t box = 0; box < 8; ++box) {
        for (uint32_t bits = 0; bits < 64; ++bits) {        // the first bit lowest
            const uint32_t row = (bits & 1) << 1 | bits >> 5, column = (bits >> 1 & 1) << 3 | (bits >> 2 & 1) << 2 | (bits >> 3 & 1) << 1 | (bits >> 4 & 1);
            const uint32_t value = uint32_t(kBoxes[box][row * 16 + column]) << (28 - 4 * box);
            uint32_t permuted = 0;
            for (uint32_t n = 0; n < 32; ++n) permuted |= (value >> (32 - kP[n]) & 1) << (31 - n);
            out[box][bits] = turned(permuted);
        }
    }
    return out;
}();

uint32_t load(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
void store(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v); }

// The initial permutation is five exchanges of bits between the halves, and the final one the same five from the last to the first.
void exchange(uint32_t& a, uint32_t& b, int shift, uint32_t mask) {
    const uint32_t bits = (a >> shift ^ b) & mask;
    b ^= bits;
    a ^= bits << shift;
}
void first_permutation(uint32_t& left, uint32_t& right) {
    exchange(left, right, 4, 0x0F0F0F0F);
    exchange(left, right, 16, 0x0000FFFF);
    exchange(right, left, 2, 0x33333333);
    exchange(right, left, 8, 0x00FF00FF);
    exchange(left, right, 1, 0x55555555);
}
void last_permutation(uint32_t& left, uint32_t& right) {
    exchange(left, right, 1, 0x55555555);
    exchange(right, left, 8, 0x00FF00FF);
    exchange(right, left, 2, 0x33333333);
    exchange(left, right, 16, 0x0000FFFF);
    exchange(left, right, 4, 0x0F0F0F0F);
}

uint32_t half_round(uint32_t half, const uint32_t (&key)[2]) {
    const uint32_t odd = half ^ key[0], even = std::rotr(half ^ key[1], 4);
    return kSp[0][odd >> 2 & 63] ^ kSp[2][odd >> 10 & 63] ^ kSp[4][odd >> 18 & 63] ^ kSp[6][odd >> 26] ^
           kSp[1][even >> 2 & 63] ^ kSp[3][even >> 10 & 63] ^ kSp[5][even >> 18 & 63] ^ kSp[7][even >> 26];
}
}  // namespace

void des_key(DesTable& table, const uint8_t* key) {
    const uint64_t k = uint64_t(load(key)) << 32 | load(key + 4);
    uint32_t c = 0, d = 0;                                  // 28 bits each
    for (int n = 0; n < 28; ++n) {
        c = c << 1 | uint32_t(k >> (64 - kPc1[n]) & 1);
        d = d << 1 | uint32_t(k >> (64 - kPc1[n + 28]) & 1);
    }
    const auto turn = [](uint32_t v, int by) { return (v << by | v >> (28 - by)) & 0x0FFFFFFF; };
    for (uint32_t r = 0; r < kDesRounds; ++r) {
        const int by = r < 2 || r == 8 || r == 15 ? 1 : 2;
        c = turn(c, by);
        d = turn(d, by);
        const uint64_t cd = uint64_t(c) << 28 | d;
        uint32_t odd = 0, even = 0;
        for (uint32_t n = 0; n < 48; ++n) {
            const uint32_t bit = uint32_t(cd >> (56 - kPc2[n]) & 1), box = n / 6;
            (box % 2 ? even : odd) |= bit << (box / 2 * 8 + 2 + n % 6);
        }
        table.round[r][0] = odd;
        table.round[r][1] = std::rotl(even, 4);
    }
}

void des_crypt(const DesTable& table, uint8_t* out, const uint8_t* in, bool encrypt) {
    uint32_t left = load(in), right = load(in + 4);
    first_permutation(left, right);
    left = turned(left);
    right = turned(right);
    for (uint32_t r = 0; r < kDesRounds; r += 2) {
        left ^= half_round(right, table.round[encrypt ? r : 15 - r]);
        right ^= half_round(left, table.round[encrypt ? r + 1 : 14 - r]);
    }
    uint32_t first = standard(right), second = standard(left);          // the last round does not change sides
    last_permutation(first, second);
    store(out, first);
    store(out + 4, second);
}

void des3_crypt(const DesTable* tables, uint8_t* out, const uint8_t* in, bool encrypt) {
    des_crypt(tables[encrypt ? 0 : 2], out, in, encrypt);
    des_crypt(tables[1], out, out, !encrypt);
    des_crypt(tables[encrypt ? 2 : 0], out, out, encrypt);
}

}  // namespace nue::legacy::xbox::system::xc
