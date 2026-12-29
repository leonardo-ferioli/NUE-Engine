// The steps of AES, SHA-1 and SHA-256 that ARMv8 has instructions for, as FIPS 197 and FIPS 180-4 describe them: the field is multiplied in bit by bit, the substitution
// is found by trying, and the state of a hash is one long number that turns.
#pragma once
#include "a64/vector/state.hpp"

namespace vector_test {

namespace aes {
inline uint8_t times(uint8_t x, uint8_t y) {                                // modulo x^8 + x^4 + x^3 + x + 1
    uint32_t r = 0;
    for (int bit = 0; bit < 8; ++bit) if (y >> bit & 1) r ^= uint32_t(x) << bit;
    for (int bit = 14; bit >= 8; --bit) if (r >> bit & 1) r ^= 0x11Bu << (bit - 8);
    return uint8_t(r);
}
struct Boxes {
    uint8_t to[256], back[256];
    Boxes() {
        for (int v = 0; v < 256; ++v) {
            uint8_t inverse = 0;
            for (int k = 1; k < 256; ++k) if (times(uint8_t(v), uint8_t(k)) == 1) inverse = uint8_t(k);
            uint8_t r = 0;
            for (int bit = 0; bit < 8; ++bit) {
                const int sum = (inverse >> bit) + (inverse >> ((bit + 4) & 7)) + (inverse >> ((bit + 5) & 7)) + (inverse >> ((bit + 6) & 7)) + (inverse >> ((bit + 7) & 7)) + (0x63 >> bit);
                r |= uint8_t((sum & 1) << bit);
            }
            to[v] = r;
            back[r] = uint8_t(v);
        }
    }
};
inline const Boxes& boxes() { static const Boxes b; return b; }
inline U128 substituted(U128 v, bool back) {
    U128 r = 0;
    for (int i = 0; i < 16; ++i) put(r, 8, i, (back ? boxes().back : boxes().to)[get(v, 8, i)]);
    return r;
}
inline U128 rows(U128 v, bool back) {                                       // row k moves k columns to the left, or back to the right
    U128 r = 0;
    for (int row = 0; row < 4; ++row) for (int column = 0; column < 4; ++column) {
        const int other = (column + row) & 3;
        if (back) put(r, 8, 4 * other + row, get(v, 8, 4 * column + row));
        else put(r, 8, 4 * column + row, get(v, 8, 4 * other + row));
    }
    return r;
}
inline U128 columns(U128 v, bool back) {
    static constexpr uint8_t kTo[4] = {2, 3, 1, 1}, kBack[4] = {14, 11, 13, 9};
    U128 r = 0;
    for (int column = 0; column < 4; ++column) for (int row = 0; row < 4; ++row) {
        uint8_t sum = 0;
        for (int k = 0; k < 4; ++k) sum = uint8_t(sum ^ times(uint8_t(get(v, 8, 4 * column + k)), (back ? kBack : kTo)[(k - row) & 3]));
        put(r, 8, 4 * column + row, sum);
    }
    return r;
}
}  // namespace aes

namespace sha {
inline uint32_t rotated(uint32_t v, int left) { return v << left | v >> (32 - left); }
inline uint32_t word(U128 v, int i) { return uint32_t(get(v, 32, i)); }
inline U128 words(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return U128(d) << 96 | U128(c) << 64 | U128(b) << 32 | a; }

inline U128 one_rounds(uint32_t kind, U128 x, uint32_t y, U128 w) {         // the state y:x turns by a word with each round
    for (int e = 0; e < 4; ++e) {
        const uint32_t b = word(x, 1), c = word(x, 2), d = word(x, 3);
        const uint32_t f = kind == 0 ? ((c ^ d) & b) ^ d : kind == 1 ? b ^ c ^ d : (b & c) | ((b | c) & d);
        y += rotated(word(x, 0), 5) + f + word(w, e);
        put(x, 32, 1, rotated(b, 30));
        const uint32_t out = word(x, 3);
        x = x << 32 | y;
        y = out;
    }
    return x;
}
inline U128 one_schedule_first(U128 a, U128 b, U128 c) { return (b << 64 | a >> 64) ^ a ^ c; }
inline U128 one_schedule_second(U128 a, U128 b) {
    const U128 t = a ^ b >> 32;
    return words(rotated(word(t, 0), 1), rotated(word(t, 1), 1), rotated(word(t, 2), 1), rotated(word(t, 3), 1) ^ rotated(word(t, 0), 2));
}
inline uint32_t mixed(uint32_t v, int a, int b, int c) { return rotated(v, 32 - a) ^ rotated(v, 32 - b) ^ rotated(v, 32 - c); }
inline U128 two_rounds(U128 x, U128 y, U128 w, bool first) {
    for (int e = 0; e < 4; ++e) {
        const uint32_t choose = ((word(y, 1) ^ word(y, 2)) & word(y, 0)) ^ word(y, 2), most = (word(x, 0) & word(x, 1)) | ((word(x, 0) | word(x, 1)) & word(x, 2));
        const uint32_t t = word(y, 3) + mixed(word(y, 0), 6, 11, 25) + choose + word(w, e);
        const uint32_t over = word(x, 3) + t;
        put(y, 32, 3, t + mixed(word(x, 0), 2, 13, 22) + most);
        const uint32_t out = word(y, 3);                                    // the 256 bits y:x turn by a word
        y = y << 32 | over;
        x = x << 32 | out;
    }
    return first ? x : y;
}
inline U128 two_schedule_first(U128 a, U128 b) {
    U128 r = 0;
    for (int e = 0; e < 4; ++e) {
        const uint32_t v = e < 3 ? word(a, e + 1) : word(b, 0);
        put(r, 32, e, word(a, e) + (rotated(v, 25) ^ rotated(v, 14) ^ v >> 3));
    }
    return r;
}
inline U128 two_schedule_second(U128 a, U128 b, U128 c) {
    U128 r = 0;
    for (int e = 0; e < 4; ++e) {
        const uint32_t v = e < 2 ? word(c, e + 2) : word(r, e - 2), beside = e < 3 ? word(b, e + 1) : word(c, 0);
        put(r, 32, e, word(a, e) + beside + (rotated(v, 15) ^ rotated(v, 13) ^ v >> 10));
    }
    return r;
}
}  // namespace sha

}  // namespace vector_test
