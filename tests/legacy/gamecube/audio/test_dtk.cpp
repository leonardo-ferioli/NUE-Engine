// The decoder of the disc's sound: by hand, and against an encoder.
#include "encode_dtk.hpp"
#include "nue_legacy/gamecube/audio/audio.hpp"
#include "nue_test.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace nue::legacy;

namespace {
struct Decoder {
    int32_t history[4] = {};
    std::vector<int16_t> block(const std::vector<uint8_t>& bytes) {
        std::vector<int16_t> out(56);
        gamecube::decode_dtk(std::span<const uint8_t, 32>(bytes.data(), 32), history, std::span<int16_t, 56>(out.data(), 56));
        return out;
    }
};
std::vector<uint8_t> bytes(uint8_t left, uint8_t right, uint8_t steps) {
    std::vector<uint8_t> b(32, steps);
    b[0] = b[2] = left;
    b[1] = b[3] = right;
    return b;
}
}  // namespace

TEST_CASE(by_hand) {
    Decoder d;
    // No filter. Left is the lower half of a byte and right the upper: 1 << 12 moved down by 4, and -2 << 12 moved down by 12.
    std::vector<int16_t> out = d.block(bytes(0x04, 0x0C, 0xE1));
    for (size_t i = 0; i < 28; ++i) { CHECK_EQ(out[2 * i], 256); CHECK_EQ(out[2 * i + 1], -2); }
    CHECK_EQ(d.history[0], 256 * 64);
    CHECK_EQ(d.history[1], -2 * 64);
    CHECK_EQ(d.history[2], 256 * 64);
    CHECK_EQ(d.history[3], -2 * 64);

    // The first filter lets the sound go down to 60/64 with every sample; what is lost below a step stays in the history.
    out = d.block(bytes(0x10, 0x00, 0x00));
    CHECK_EQ(out[0], 240);
    CHECK_EQ(out[2], 225);
    CHECK_EQ(out[4], 210);                                          // 210.94
    CHECK_EQ(out[6], 197);                                          // 197.75
    CHECK_EQ(out[1], 0);

    // The second one, from two samples of 1000: 115/64 of the last less 52/64 of the one before.
    Decoder e;
    e.history[0] = e.history[2] = 1000 * 64;
    e.history[1] = e.history[3] = -1000 * 64;
    out = e.block(bytes(0x2C, 0x3C, 0x00));
    CHECK_EQ(out[0], 984);                                          // 984.375
    CHECK_EQ(out[2], 956);                                          // 984.375 * 115 / 64 - 1000 * 52 / 64 = 956.30
    CHECK_EQ(out[1], -672);                                         // the third: 98 less 55: -671.875, rounded down
}

TEST_CASE(it_stays_in_range) {
    Decoder d;
    std::vector<int16_t> out;
    for (int i = 0; i < 20; ++i) out = d.block(bytes(0x20, 0x20, 0x87));        // always up on the left, always down on the right
    CHECK_EQ(out[54], 32767);
    CHECK_EQ(out[55], -32768);
    for (const int32_t h : d.history) CHECK(h < 0x400000 && h >= -0x400000);
    for (int i = 0; i < 400; ++i) out = d.block(bytes(0x1F, 0x1F, 0x00));       // and it finds its way back
    CHECK(std::abs(out[54]) < 2 && std::abs(out[55]) < 2);
}

TEST_CASE(against_an_encoder) {
    constexpr size_t kBlocks = 200;
    std::vector<int16_t> pcm(kBlocks * 56);
    for (size_t i = 0; i < pcm.size() / 2; ++i) {
        const double t = double(i) / 48000;
        pcm[2 * i] = int16_t(12000 * std::sin(6.283185307 * 440 * t) + 6000 * std::sin(6.283185307 * 2500 * t));
        pcm[2 * i + 1] = int16_t(20000 * std::sin(6.283185307 * 97 * t));
    }
    for (int filter = -1; filter < 4; ++filter) {
        dtk::Encoder encoder;
        Decoder decoder;
        double signal[2] = {}, noise[2] = {};
        int filters = 0;
        for (size_t b = 0; b < kBlocks; ++b) {
            const std::vector<uint8_t> block = encoder.block(std::span(pcm).subspan(b * 56, 56), filter);
            filters |= 1 << (block[0] >> 4);
            const std::vector<int16_t> out = decoder.block(block);
            for (size_t i = 0; i < 56; ++i) {
                const double wanted = pcm[b * 56 + i], off = out[i] - wanted;
                signal[i & 1] += wanted * wanted;
                noise[i & 1] += off * off;
            }
            CHECK_EQ(encoder.last[0], int64_t(decoder.history[0]));             // both have come to the same place
            CHECK_EQ(encoder.before[1], int64_t(decoder.history[3]));
        }
        const double left = 10 * std::log10(signal[0] / noise[0]), right = 10 * std::log10(signal[1] / noise[1]);
        std::printf("  filter %2d: %.1f dB left, %.1f dB right\n", filter, left, right);
        CHECK(left > (filter < 0 ? 40 : 20));
        CHECK(right > (filter < 0 ? 50 : 20));
        if (filter >= 0) CHECK_EQ(filters, 1 << filter);
    }
}

TEST_MAIN_BEGIN
RUN(by_hand);
RUN(it_stays_in_range);
RUN(against_an_encoder);
TEST_MAIN_END
