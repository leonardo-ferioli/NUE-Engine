// The functions of guest.cpp that are written by hand, against the same in C++ and against the answers of the standards.
#include "a64/vector/run.hpp"
#include "a64/float/guest.hpp"

#include <bit>
#include <cmath>

using namespace nue::legacy::arm;

namespace vector_test {
namespace {

using float_test::Guest;

void of_numbers(Guest& g) {
    Random r(5);
    const auto single = [&] { return float(int32_t(r())) * 0x1p-24f; };
    for (int k = 0; k < 200; ++k) {
        std::vector<float> n(4 * (1 + r.below(40))), m(n.size());
        float sum[4] = {};
        for (size_t i = 0; i < n.size(); ++i) n[i] = single(), m[i] = single(), sum[i & 3] = std::fma(n[i], m[i], sum[i & 3]);
        const float wanted = (sum[0] + sum[1]) + (sum[2] + sum[3]);
        CHECK_EQ(std::bit_cast<uint32_t>(g.call<float>("dot", n.data(), m.data(), uint64_t(n.size()))), std::bit_cast<uint32_t>(wanted));
        float a[16], b[16], product[16];
        for (float& v : a) v = single();
        for (float& v : b) v = single();
        g.call<uint64_t>("matrix", product, a, b);
        bool same = true;
        for (int column = 0; column < 4; ++column) for (int row = 0; row < 4; ++row) {
            float v = a[row] * b[4 * column];
            for (int i = 1; i < 4; ++i) v = std::fma(a[4 * i + row], b[4 * column + i], v);
            same = same && std::bit_cast<uint32_t>(v) == std::bit_cast<uint32_t>(product[4 * column + row]);
        }
        CHECK(same);
    }
}

void of_bytes(Guest& g) {
    Random r(6);
    std::vector<uint8_t> pixels(64 * 5), before;
    for (uint8_t& v : pixels) v = uint8_t(r());
    before = pixels;
    g.call<uint64_t>("swap_colours", pixels.data(), uint64_t(4));
    bool same = true;
    for (size_t i = 0; i < pixels.size(); ++i) same = same && pixels[i] == before[i < 256 && !(i & 1) ? i ^ 2 : i];                             // the last sixteen are not asked for
    CHECK(same);
    std::vector<uint8_t> coloured(24 * 6), grey(8 * 7, 0xEE);
    for (uint8_t& v : coloured) v = uint8_t(r.below(4) ? r() : 255);
    g.call<uint64_t>("grey", grey.data(), coloured.data(), uint64_t(6));
    same = true;
    for (size_t i = 0; i < grey.size(); ++i) same = same && grey[i] == (i < 48 ? (coloured[3 * i] * 77 + coloured[3 * i + 1] * 150 + coloured[3 * i + 2] * 29) >> 8 : 0xEE);
    CHECK(same);

    uint8_t table[64], which[16], found[64];
    for (uint8_t& v : table) v = uint8_t(r() | 1);
    for (int k = 0; k < 50; ++k) {
        for (uint8_t& v : which) v = uint8_t(k == 0 ? 15 + 16 * r.below(5) : r.below(5) ? r.below(66) : r());                                    // the last of each register, and what lies beyond
        g.call<uint64_t>("tables", table, which, found);
        same = true;
        for (int registers = 1; registers <= 4; ++registers) for (int i = 0; i < 16; ++i) same = same && found[16 * (registers - 1) + i] == (which[i] < 16 * registers ? table[which[i]] : 0);
        CHECK(same);
    }

    alignas(16) uint8_t text[256];
    for (int k = 0; k < 300; ++k) {
        for (uint8_t& v : text) v = uint8_t(1 + r.below(40));
        const uint8_t wanted = uint8_t(1 + r.below(44));
        const uint64_t length = r.below(241);
        uint64_t at = 0;
        while (at < length && text[at] != wanted) ++at;
        const uint64_t answer = g.call<uint64_t>("find", text, uint32_t(wanted), length), first = uint64_t(reinterpret_cast<uintptr_t>(text));
        CHECK_EQ(answer, at < length ? first + at : 0);
    }

    uint8_t from[64], to[64];
    for (uint8_t& v : from) v = uint8_t(r());
    const uint64_t stack = g.c.x[31];
    CHECK_EQ(g.call<uint64_t>("over_the_stack", from, to), stack);                                   // ld1 has given the stack back
    same = true;
    for (int i = 0; i < 64; ++i) same = same && to[i] == from[16 * (i & 3) + i / 4];
    CHECK(same);
}

void of_ciphers(Guest& g) {
    // FIPS 197, appendix C.1.
    uint8_t keys[176], block[16];
    static constexpr uint8_t kCipher[16] = {0x69, 0xC4, 0xE0, 0xD8, 0x6A, 0x7B, 0x04, 0x30, 0xD8, 0xCD, 0xB7, 0x80, 0x70, 0xB4, 0xC5, 0x5A};
    for (int i = 0; i < 16; ++i) keys[i] = uint8_t(i), block[i] = uint8_t(i * 0x11);
    uint8_t round = 1;
    for (int i = 16; i < 176; i += 4) {
        uint8_t word[4];
        std::memcpy(word, keys + i - 4, 4);
        if (i % 16 == 0) {
            const uint8_t first = word[0];
            for (int k = 0; k < 4; ++k) word[k] = aes::boxes().to[k < 3 ? word[k + 1] : first];
            word[0] ^= round;
            round = aes::times(round, 2);
        }
        for (int k = 0; k < 4; ++k) keys[i + k] = uint8_t(keys[i - 16 + k] ^ word[k]);
    }
    g.call<uint64_t>("aes_encrypt", block, keys);
    CHECK(!std::memcmp(block, kCipher, 16));
    g.call<uint64_t>("aes_decrypt", block, keys + 160, uint64_t(0) - 16);
    bool same = true;
    for (int i = 0; i < 16; ++i) same = same && block[i] == i * 0x11;
    CHECK(same);

    // FIPS 180-4: the constants are the first bits behind the point of roots of prime numbers. "abc" is the example of its appendices.
    uint32_t constants[64], state[8];
    int primes = 0;
    for (uint32_t p = 2; primes < 64; ++p) {
        bool prime = true;
        for (uint32_t k = 2; k * k <= p; ++k) prime = prime && p % k;
        if (!prime) continue;
        const double third = std::cbrt(double(p)), half = std::sqrt(double(p));
        constants[primes] = uint32_t((third - std::floor(third)) * 0x1p32);
        if (primes < 8) state[primes] = uint32_t((half - std::floor(half)) * 0x1p32);
        ++primes;
    }
    uint8_t message[64] = {'a', 'b', 'c', 0x80};
    message[63] = 24;
    g.call<uint64_t>("sha256", state, message, constants);
    static constexpr uint32_t kTwo[] = {0xBA7816BF, 0x8F01CFEA, 0x414140DE, 0x5DAE2223, 0xB00361A3, 0x96177A9C, 0xB410FF61, 0xF20015AD};
    for (int i = 0; i < 8; ++i) CHECK_EQ(state[i], kTwo[i]);
    uint32_t five[] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    static constexpr uint32_t kRounds[] = {0x5A827999, 0x6ED9EBA1, 0x8F1BBCDC, 0xCA62C1D6}, kOne[] = {0xA9993E36, 0x4706816A, 0xBA3E2571, 0x7850C26C, 0x9CD0D89D};
    g.call<uint64_t>("sha1", five, message, kRounds);
    for (int i = 0; i < 5; ++i) CHECK_EQ(five[i], kOne[i]);
}

}  // namespace

void hand_written(const std::filesystem::path& folder) {
    static Guest g(folder);
    of_numbers(g);
    of_bytes(g);
    of_ciphers(g);
}

}  // namespace vector_test
