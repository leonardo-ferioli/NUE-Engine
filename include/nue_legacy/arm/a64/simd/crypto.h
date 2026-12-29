// The instructions for AES, SHA-1 and SHA-256 of ARMv8's cryptographic extension, from the equations of FIPS 197 and FIPS 180-4: the steps that each takes over, not the
// whole ciphers. A byte or a word at a time, the same on every host.
#pragma once
#include "nue_legacy/arm/a64/simd/lanes.h"

#include <array>
#include <bit>

namespace nue::legacy::arm {

namespace a64_crypto {
constexpr uint8_t doubled(uint8_t v) { return uint8_t(v << 1 ^ (v & 0x80 ? 0x1B : 0)); }     // times x modulo x^8 + x^4 + x^3 + x + 1
struct Boxes {
    std::array<uint8_t, 256> forward{}, backward{};
    constexpr Boxes() {
        uint8_t p = 1, q = 1;                                                                // p runs through every number but 0 by times 3, q is one divided by it
        do {
            p = uint8_t(p ^ doubled(p));
            q = uint8_t(q ^ q << 1);
            q = uint8_t(q ^ q << 2);
            q = uint8_t(q ^ q << 4);
            if (q & 0x80) q ^= 0x09;
            const uint8_t v = uint8_t(q ^ std::rotl(q, 1) ^ std::rotl(q, 2) ^ std::rotl(q, 3) ^ std::rotl(q, 4) ^ 0x63);
            forward[p] = v;
            backward[v] = p;
        } while (p != 1);
        forward[0] = 0x63;
        backward[0x63] = 0;
    }
};
inline constexpr Boxes kBoxes{};
using Words = A64Lanes<uint32_t>;
using Bytes = A64Lanes<uint8_t>;
}  // namespace a64_crypto

// ---- AES. A register is the state: byte 4 * column + row
A64_FN A64Q a64_aese(A64Q d, A64Q n) {                                                       // add the key, SubBytes, ShiftRows
    const a64_crypto::Bytes x = a64_lanes<uint8_t>(a64_eor(d, n));
    a64_crypto::Bytes r{};
    for (int i = 0; i < 16; ++i) r[i] = a64_crypto::kBoxes.forward[x[(i + 4 * (i & 3)) & 15]];
    return (A64Q)r;
}
A64_FN A64Q a64_aesd(A64Q d, A64Q n) {
    const a64_crypto::Bytes x = a64_lanes<uint8_t>(a64_eor(d, n));
    a64_crypto::Bytes r{};
    for (int i = 0; i < 16; ++i) r[i] = a64_crypto::kBoxes.backward[x[(i - 4 * (i & 3)) & 15]];
    return (A64Q)r;
}
A64_FN a64_crypto::Bytes a64_doubled(a64_crypto::Bytes x) {
    return (x << a64_all<uint8_t>(1)) ^ ((a64_crypto::Bytes{} - (x >> a64_all<uint8_t>(7))) & a64_all<uint8_t>(0x1B));
}
A64_FN a64_crypto::Bytes a64_next_row(a64_crypto::Bytes x) { return __builtin_shufflevector(x, x, 1, 2, 3, 0, 5, 6, 7, 4, 9, 10, 11, 8, 13, 14, 15, 12); }
A64_FN A64Q a64_aesmc(A64Q n) {                                                              // MixColumns: 2 3 1 1
    const a64_crypto::Bytes x = a64_lanes<uint8_t>(n), sum = x ^ a64_next_row(x);
    return (A64Q)(a64_doubled(sum) ^ a64_next_row(x) ^ a64_next_row(a64_next_row(sum)));
}
A64_FN A64Q a64_aesimc(A64Q n) {                                                             // 14 11 13 9 are 2 3 1 1 behind 5 0 4 0
    const a64_crypto::Bytes x = a64_lanes<uint8_t>(n);
    return a64_aesmc((A64Q)(x ^ a64_doubled(a64_doubled(x ^ a64_next_row(a64_next_row(x))))));
}

// ---- SHA-1: four rounds of each of its three kinds. d holds a b c d, the lowest word of n is e
enum A64Sha1 { kA64Choose, kA64Parity, kA64Majority };
inline A64Q a64_sha1_rounds(A64Sha1 kind, A64Q state, A64Q n, A64Q m) {
    a64_crypto::Words x = a64_lanes<uint32_t>(state), w = a64_lanes<uint32_t>(m);
    uint32_t a = x[0], b = x[1], s = x[2], t = x[3], e = uint32_t(n);
    for (int i = 0; i < 4; ++i) {
        const uint32_t f = kind == kA64Choose ? (b & s) | (~b & t) : kind == kA64Parity ? b ^ s ^ t : (b & s) | (b & t) | (s & t);
        const uint32_t next = std::rotl(a, 5) + f + e + w[i];
        e = t, t = s, s = std::rotl(b, 30), b = a, a = next;
    }
    return (A64Q)a64_crypto::Words{a, b, s, t};
}
A64_FN A64Q a64_sha1c(A64Q d, A64Q n, A64Q m) { return a64_sha1_rounds(kA64Choose, d, n, m); }
A64_FN A64Q a64_sha1p(A64Q d, A64Q n, A64Q m) { return a64_sha1_rounds(kA64Parity, d, n, m); }
A64_FN A64Q a64_sha1m(A64Q d, A64Q n, A64Q m) { return a64_sha1_rounds(kA64Majority, d, n, m); }
A64_FN A64Q a64_sha1h(A64Q n) { return std::rotl(uint32_t(n), 30); }
// The next four words of the message, w[16..19] from w[0..3] in d, w[4..7] in n, w[8..11] in m: first the exclusive or, then with w[13..15] the rotation.
A64_FN A64Q a64_sha1su0(A64Q d, A64Q n, A64Q m) {
    const a64_crypto::Words x = a64_lanes<uint32_t>(d);
    return (A64Q)(x ^ __builtin_shufflevector(x, a64_lanes<uint32_t>(n), 2, 3, 4, 5) ^ a64_lanes<uint32_t>(m));
}
A64_FN A64Q a64_sha1su1(A64Q d, A64Q n) {
    const a64_crypto::Words x = a64_lanes<uint32_t>(d) ^ __builtin_shufflevector(a64_lanes<uint32_t>(n), a64_crypto::Words{}, 1, 2, 3, 4);
    return (A64Q)a64_crypto::Words{std::rotl(x[0], 1), std::rotl(x[1], 1), std::rotl(x[2], 1), std::rotl(x[3], 1) ^ std::rotl(x[0], 2)};
}

// ---- SHA-256: four rounds. The state is a b c d and e f g h; sha256h gives the new first half, sha256h2 the second
inline A64Q a64_sha256_rounds(A64Q first, A64Q second, A64Q m, bool gives_first) {
    const a64_crypto::Words x = a64_lanes<uint32_t>(first), y = a64_lanes<uint32_t>(second), w = a64_lanes<uint32_t>(m);
    uint32_t s[8] = {x[0], x[1], x[2], x[3], y[0], y[1], y[2], y[3]};
    for (int i = 0; i < 4; ++i) {
        const uint32_t e = s[4], a = s[0];
        const uint32_t one = s[7] + (std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25)) + ((e & s[5]) ^ (~e & s[6])) + w[i];
        const uint32_t two = (std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22)) + ((a & s[1]) ^ (a & s[2]) ^ (s[1] & s[2]));
        for (int k = 7; k > 0; --k) s[k] = s[k - 1];
        s[4] += one;
        s[0] = one + two;
    }
    return gives_first ? (A64Q)a64_crypto::Words{s[0], s[1], s[2], s[3]} : (A64Q)a64_crypto::Words{s[4], s[5], s[6], s[7]};
}
A64_FN A64Q a64_sha256h(A64Q d, A64Q n, A64Q m) { return a64_sha256_rounds(d, n, m, true); }
A64_FN A64Q a64_sha256h2(A64Q d, A64Q n, A64Q m) { return a64_sha256_rounds(n, d, m, false); }
A64_FN A64Q a64_sha256su0(A64Q d, A64Q n) {
    const a64_crypto::Words x = a64_lanes<uint32_t>(d), next = __builtin_shufflevector(x, a64_lanes<uint32_t>(n), 1, 2, 3, 4);
    a64_crypto::Words r = x;
    for (int i = 0; i < 4; ++i) r[i] += std::rotr(next[i], 7) ^ std::rotr(next[i], 18) ^ next[i] >> 3;
    return (A64Q)r;
}
A64_FN A64Q a64_sha256su1(A64Q d, A64Q n, A64Q m) {
    const a64_crypto::Words last = a64_lanes<uint32_t>(m);
    a64_crypto::Words r = a64_lanes<uint32_t>(d) + __builtin_shufflevector(a64_lanes<uint32_t>(n), last, 1, 2, 3, 4);
    for (int i = 0; i < 4; ++i) {                                                            // the last two words need the first two of the result
        const uint32_t from = i < 2 ? last[i + 2] : r[i - 2];
        r[i] += std::rotr(from, 17) ^ std::rotr(from, 19) ^ from >> 10;
    }
    return (A64Q)r;
}

}  // namespace nue::legacy::arm
