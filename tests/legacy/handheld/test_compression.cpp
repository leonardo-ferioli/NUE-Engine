// The formats of the BIOSes and the backward one of programs.
#include "nue_legacy/handheld/compression.hpp"
#include "nue_test.h"

#include <algorithm>
#include <string>

using namespace nue::legacy;

namespace {
using Bytes = std::vector<uint8_t>;

struct Memory final : handheld::Stream {
    explicit Memory(Bytes packed) : in(std::move(packed)) {}
    uint8_t read() override { return at < in.size() ? in[at++] : uint8_t(0); }
    void write(uint8_t v) override { out.push_back(v); }
    uint8_t written(uint32_t distance) override { return distance <= out.size() ? out[out.size() - distance] : uint8_t(0xEE); }
    Bytes in, out;
    size_t at = 0;
};
Bytes text(const char* s) { return Bytes(s, s + std::strlen(s)); }
uint32_t g_seed = 1;
uint32_t random_number() { return g_seed = g_seed * 1103515245 + 12345, g_seed >> 16; }
// Compressible: runs, repetitions and a few bytes that are neither.
Bytes some_data(size_t size) {
    Bytes data;
    while (data.size() < size) {
        const uint32_t kind = random_number() % 3, length = random_number() % 40 + 1;
        const uint8_t value = uint8_t(random_number());
        for (uint32_t i = 0; i < length && data.size() < size; ++i) {
            if (kind == 0) data.push_back(value);
            else if (kind == 1 && data.size() > 30) data.push_back(data[data.size() - 30]);
            else data.push_back(uint8_t(random_number()));
        }
    }
    return data;
}

// Packs `data` greedily into groups of a byte of flags and eight items. `least`: the smallest distance, whose number is 0 (BIOS 1, programs 3).
Bytes pack_lz(const Bytes& data, uint32_t least) {
    Bytes out;
    size_t flags_at = 0;
    uint32_t item = 8;
    for (size_t at = 0; at < data.size();) {
        if (item == 8) {
            flags_at = out.size();
            out.push_back(0);
            item = 0;
        }
        size_t best = 0, best_distance = 0;
        for (size_t distance = least; distance <= std::min<size_t>(at, 4095 + least); ++distance) {
            size_t length = 0;
            while (length < 18 && at + length < data.size() && data[at + length] == data[at + length - distance]) ++length;
            if (length > best) best = length, best_distance = distance;
        }
        if (best >= 3) {
            const uint32_t number = uint32_t(best_distance - least);
            out[flags_at] |= uint8_t(0x80 >> item);
            out.push_back(uint8_t((best - 3) << 4 | number >> 8));
            out.push_back(uint8_t(number));
            at += best;
        } else out.push_back(data[at++]);
        ++item;
    }
    return out;
}
// A program whose first `kept` bytes stay as they are.
Bytes pack_backward(const Bytes& program, size_t kept) {
    const Bytes backwards(program.rbegin(), program.rend() - std::ptrdiff_t(kept));
    Bytes packed = pack_lz(backwards, 3);
    std::reverse(packed.begin(), packed.end());
    Bytes out(program.begin(), program.begin() + std::ptrdiff_t(kept));
    out.insert(out.end(), packed.begin(), packed.end());
    uint32_t footer = 8;
    while (out.size() % 4) out.push_back(0xFF), ++footer;
    const uint32_t lengths = uint32_t(packed.size() + footer) | footer << 24, growth = uint32_t(program.size() - (out.size() + 8));
    for (uint32_t b = 0; b < 32; b += 8) out.push_back(uint8_t(lengths >> b));
    for (uint32_t b = 0; b < 32; b += 8) out.push_back(uint8_t(growth >> b));
    return out;
}
}  // namespace

TEST_CASE(headers) {
    const handheld::Header h = handheld::header(0x00012328);
    CHECK_EQ(h.kind, 2u);
    CHECK_EQ(h.parameter, 8u);
    CHECK_EQ(h.bytes, 0x123u);
}

TEST_CASE(lz) {
    // "ABC" and a copy of nine from three back: it reads what it writes.
    Memory m({0x10, 'A', 'B', 'C', 0x60, 0x02});
    CHECK(handheld::unpack_lz(m, 12));
    CHECK(m.out == text("ABCABCABCABC"));
    for (const size_t size : {1, 7, 8, 9, 1000, 20000}) {
        const Bytes data = some_data(size);
        Memory n(pack_lz(data, 1));
        CHECK(handheld::unpack_lz(n, uint32_t(size)));
        CHECK(n.out == data);
        CHECK_EQ(n.at, n.in.size());
    }
    Memory before({0x80, 0x00, 0x00});                                              // a copy when nothing is there yet
    CHECK(!handheld::unpack_lz(before, 3));
    CHECK_EQ(before.out.size(), 3u);
    Memory longer({0x40, 'x', 0xF0, 0x00});                                         // a copy that is longer than the rest
    CHECK(handheld::unpack_lz(longer, 5));
    CHECK(longer.out == text("xxxxx"));
}

TEST_CASE(huffman) {
    // Three symbols of 8 bits: 'a' is 0, 'b' is 10, 'c' is 11. The root is at 1, its children at 2 ('a') and 3 (a node, its children at 4 and 5).
    const Bytes tree = {0x02, 0x80, 'a', 0xC0, 'b', 'c'};
    const auto with = [&](uint32_t word) {
        Bytes in = tree;
        for (uint32_t b = 0; b < 32; b += 8) in.push_back(uint8_t(word >> b));
        return in;
    };
    Memory m(with(0b0'10'11'0'10'0'0'0u << 21));                                    // a b c a b a a a, from the highest bit
    CHECK(handheld::unpack_huffman(m, 8, 8));
    CHECK(m.out == text("abcabaaa"));
    // Two symbols of 4 bits, 5 and 9: the first of a pair is the low half.
    Memory n({0x01, 0xC0, 0x05, 0x09, 0x00, 0x00, 0x00, 0x40});
    CHECK(handheld::unpack_huffman(n, 2, 4));
    CHECK(n.out == Bytes({0x95, 0x55}));
    Memory out_of_itself({0x01, 0x3F, 0, 0, 0, 0, 0, 0});
    CHECK(!handheld::unpack_huffman(out_of_itself, 4, 8));
    Memory odd(with(0));
    CHECK(!handheld::unpack_huffman(odd, 4, 5));
}

TEST_CASE(run_length) {
    Memory m({0x02, 'a', 'b', 'c', 0x81, 'z', 0x00, '!'});
    CHECK(handheld::unpack_run_length(m, 8));
    CHECK(m.out == text("abczzzz!"));
    Memory cut({0xFF, 'q'});
    CHECK(handheld::unpack_run_length(cut, 5));
    CHECK(cut.out == text("qqqqq"));
}

TEST_CASE(differences) {
    Memory bytes({10, 5, 0xFF, 0});
    CHECK(handheld::undo_differences(bytes, 4, 1));
    CHECK(bytes.out == Bytes({10, 15, 14, 14}));
    Memory halves({0xFF, 0x00, 0x01, 0x00, 0x00, 0xFF});
    CHECK(handheld::undo_differences(halves, 6, 2));
    CHECK(halves.out == Bytes({0xFF, 0x00, 0x00, 0x01, 0x00, 0x00}));
    CHECK(!handheld::undo_differences(halves, 6, 3));
}

TEST_CASE(bits) {
    Memory font({0x05});                                                            // one bit to four, 2 added to ones: 1 0 1 0 0 0 0 0
    CHECK(handheld::unpack_bits(font, {1, 1, 4, 2}));
    CHECK(font.out == Bytes({0x03, 0x03, 0x00, 0x00}));
    Memory zeros({0x05});
    CHECK(handheld::unpack_bits(zeros, {1, 1, 4, 0x80000002}));
    CHECK(zeros.out == Bytes({0x23, 0x23, 0x22, 0x22}));
    Memory wide({0x21});
    CHECK(handheld::unpack_bits(wide, {1, 4, 32, 0}));
    CHECK(wide.out == Bytes({1, 0, 0, 0, 2, 0, 0, 0}));
    CHECK(!handheld::unpack_bits(wide, {1, 3, 8, 0}));
}

TEST_CASE(backward_vector) {
    const Bytes packed = {0x4E, 0x55, 0x45, 0x21, 0x01, 0x60, 0x01, 0xF0, 0x20, 0x4E, 0x55, 0x45, 0x21, 0x06, 0xFF, 0xFF, 0x14, 0x00, 0x00, 0x0A, 0x0C, 0x00, 0x00, 0x00};
    std::string error;
    const auto out = handheld::unpack_backward(packed, &error);
    CHECK(out && *out == text("NUE!NUE NUE NUE NUE NUE NUE NUE NUE!"));
    Bytes huge = packed;
    std::fill(huge.end() - 4, huge.end(), uint8_t(0xFF));
    CHECK(!handheld::unpack_backward(huge, &error) && !error.empty());
    CHECK(!handheld::unpack_backward(Bytes(7), nullptr));
    CHECK(!handheld::unpack_backward(Bytes(16), nullptr));                          // a footer of zeros
}

TEST_CASE(backward_programs) {
    for (const size_t size : {2000, 2001, 2002, 2003, 30000}) {
        const Bytes program = some_data(size);
        const Bytes packed = pack_backward(program, size / 4);
        CHECK(packed.size() < program.size());
        std::string error;
        const auto out = handheld::unpack_backward(packed, &error);
        CHECK(out && *out == program);
        for (size_t cut = 0; cut < packed.size(); cut += 97) {                      // whatever the bytes are, nothing is touched outside (the sanitizers' job)
            Bytes damaged = packed;
            damaged[cut] ^= uint8_t(1 + random_number() % 255);
            (void)handheld::unpack_backward(damaged, nullptr);
        }
    }
}

TEST_MAIN_BEGIN
RUN(headers);
RUN(lz);
RUN(huffman);
RUN(run_length);
RUN(differences);
RUN(bits);
RUN(backward_vector);
RUN(backward_programs);
TEST_MAIN_END
