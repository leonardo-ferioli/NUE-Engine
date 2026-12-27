// The programs of programs.hpp against plain C++ that does the same.
#include "run.hpp"

#include <cmath>
#include <utility>

namespace simd_test {
using namespace simd_guest;
namespace {

float number(Random& r) { return float(int(r.below(20001)) - 10000) * 0.001f; }

void transposes(Run& r) {
    for (const char* name : {"transpose_halves", "transpose_unpacked"}) {
        for (uint32_t n = 0; n < 16; ++n) { r.put(kIn + 4 * n, 0x7F800100u + n); r.put(kOut + 4 * n, 0u); }           // no numbers: the bits have to arrive as they are
        r.call(name, {kOut, kIn});
        for (uint32_t row = 0; row < 4; ++row) for (uint32_t column = 0; column < 4; ++column) CHECK_EQ(r.get<uint32_t>(kOut + 16 * row + 4 * column), 0x7F800100u + 4 * column + row);
    }
}

void transforms(Run& r) {
    Random random{20};
    constexpr uint32_t kVectors = 50;
    float m[4][4], v[kVectors][4];
    for (auto& row : m) for (float& f : row) f = number(random);
    for (auto& one : v) for (float& f : one) f = number(random);
    for (uint32_t n = 0; n < 16; ++n) r.put(kMore + 4 * n, m[n / 4][n % 4]);
    for (uint32_t n = 0; n < 4 * kVectors; ++n) r.put(kIn + 4 * n, v[n / 4][n % 4]);
    r.call("transform", {kOut, kMore, kIn, kVectors});
    for (uint32_t n = 0; n < kVectors; ++n) {
        for (uint32_t k = 0; k < 4; ++k) {
            float want = v[n][0] * m[0][k];
            for (int row = 1; row < 4; ++row) want = want + v[n][row] * m[row][k];
            CHECK_EQ(r.get<uint32_t>(kOut + 16 * n + 4 * k), bits(want));
        }
    }
}

void normals(Run& r) {
    Random random{21};
    for (int n = 0; n < 200; ++n) {
        float v[4];
        for (uint32_t k = 0; k < 4; ++k) r.put(kIn + 4 * k, v[k] = number(random));
        const double answer = r.call_float("normalise", {kIn});
        const float length = v[2] * v[2] + (v[1] * v[1] + v[0] * v[0]);
        const float scale = float(1 / std::sqrt(double(length)));
        CHECK(answer == double(length));
        for (uint32_t k = 0; k < 4; ++k) CHECK_EQ(r.get<uint32_t>(kIn + 4 * k), bits(v[k] * scale));
    }
}

void selects(Run& r) {
    Random random{22};
    for (int n = 0; n < 200; ++n) {
        float a[4], b[4];
        uint32_t less = 0;
        for (uint32_t k = 0; k < 4; ++k) {
            r.put(kIn + 4 * k, a[k] = number(random));
            r.put(kMore + 4 * k, b[k] = number(random) + 11);
            less |= uint32_t(a[k] < b[k]) << k;
        }
        CHECK_EQ(r.call("select", {kOut, kIn, kMore}), less);
        for (uint32_t k = 0; k < 4; ++k) {
            CHECK_EQ(r.get<uint32_t>(kOut + 4 * k), bits(a[k] < b[k] ? a[k] : b[k]));
            CHECK_EQ(r.get<uint32_t>(kOut + 16 + 4 * k), bits(a[k]) | 0x80000000u);
            CHECK_EQ(r.get<uint32_t>(kOut + 32 + 4 * k), bits(1 / b[k]));
        }
    }
}

void orders(Run& r) {
    const uint32_t nan = 0x7FC00000;
    const struct { uint32_t a, b, want; } rows[] = {{bits(1), bits(2), 1}, {bits(2), bits(1), 4}, {bits(3), bits(3), 2}, {bits(0), bits(-0.0f), 2}, {bits(-1), bits(-2), 4}, {nan, bits(1), 264}, {bits(1), nan, 264},
                                                    {nan, nan, 264}, {0xFF800000, 0x7F800000, 1}, {0x00000001, 0x00000000, 4}};
    for (const auto& row : rows) CHECK_EQ(r.call("order", {row.a, row.b}), row.want);
}

// Rounding and flush-to-zero as the guest sets them, and that they are gone again afterwards. By the rounding field: nearest, down, up, towards 0.
void modes(Run& r) {
    static constexpr uint32_t kQuotient[4] = {0x3F555555, 0x3F555555, 0x3F555556, 0x3F555555};     // 2.5 / 3
    static constexpr uint32_t kInteger[4] = {2, 2, 3, 2};                                    // of 2.5
    static constexpr uint32_t kSum[4] = {0xC0000000, 0xC0000000, 0xBFFFFFFF, 0xBFFFFFFF};    // -2 + 2^-30
    const auto out = [&](uint32_t n) { return r.get<uint32_t>(kOut + 4 * n); };
    for (const uint32_t mode : {kNearest, kDown, kUp, kToZero, kFlush}) {
        const uint32_t direction = mode >> 13 & 3;
        r.call("with_mode", {mode, bits(0x1p-100f), bits(0x1p-40f)});
        CHECK_EQ(out(0), mode == kFlush ? 0u : 0x200u);                                      // 2^-140, a denormal
        CHECK_EQ(out(4), mode);
        CHECK_EQ(out(5), 0x200u);
        CHECK_EQ(r.guest.ctx.mxcsr, 0x1F80u);
        r.call("with_mode", {mode, bits(2.5f), bits(3.0f)});
        CHECK_EQ(out(1), kQuotient[direction]);
        CHECK_EQ(out(2), bits(5.5f));
        CHECK_EQ(out(3), kInteger[direction]);
        r.call("with_mode", {mode, bits(-2.0f), bits(0x1p-30f)});
        CHECK_EQ(out(2), kSum[direction]);
        CHECK_EQ(out(3), 0xFFFFFFFEu);
    }
}

void mixes(Run& r) {
    Random random{23};
    constexpr uint32_t kSamples = 400;
    std::vector<int16_t> a(kSamples), b(kSamples);
    for (uint32_t n = 0; n < kSamples; ++n) {
        a[n] = n % 7 == 0 ? INT16_MIN : n % 7 == 1 ? INT16_MAX : int16_t(random.next());
        b[n] = n % 5 == 0 ? INT16_MIN : n % 5 == 1 ? INT16_MAX : int16_t(random.next());
        r.put(kIn + 2 * n, a[n]);
        r.put(kMore + 2 * n, b[n]);
    }
    for (const auto& [va, vb] : {std::pair<int, int>{0x4000, 0x4000}, {0x7FFF, -0x8000}, {-0x7FFF, 0x1234}}) {
        for (uint32_t n = 0; n < 4; ++n) r.put(kTemporary + 2 * n, int16_t(n % 2 ? vb : va));
        r.call("mix", {kOut, kIn, kMore, kTemporary, kSamples / 4});
        int clamped = 0;
        for (uint32_t n = 0; n < kSamples; ++n) {
            const int sum = (a[n] * va + b[n] * vb) >> 14, want = sum < INT16_MIN ? INT16_MIN : sum > INT16_MAX ? INT16_MAX : sum;
            clamped += want != sum;
            CHECK_EQ(int(r.get<int16_t>(kOut + 2 * n)), want);
        }
        CHECK(clamped > 0);
    }
}

void pictures(Run& r) {
    Random random{24};
    constexpr uint32_t kBytes = 160;
    std::vector<uint8_t> picture(kBytes);
    for (uint32_t n = 0; n < kBytes; ++n) {
        picture[n] = random.below(2) ? uint8_t(random.next()) : 0;
        r.put(kIn + n, picture[n]);
        r.put(kOut + n, uint8_t(0xAA));
    }
    uint32_t last = 0;
    for (uint32_t n = 0; n < 8; ++n) last |= uint32_t(picture[kBytes - 8 + n] != 0) << n;
    CHECK_EQ(r.call("draw", {kOut, kIn, kBytes / 8}), last);
    for (uint32_t n = 0; n < kBytes; ++n) CHECK_EQ(r.get<uint8_t>(kOut + n), picture[n] ? picture[n] : 0xAA);
}

void media(Run& r) {
    CHECK(r.call_float("after_media", {10, bits(0.5f)}) == 40.5);
    CHECK(r.call_float("after_media", {uint32_t(-7), bits(0.25f)}) == -27.75);

    r.call("media_state", {kOut});
    const auto empties = [&](uint32_t image) { int n = 0; for (int k = 0; k < 8; ++k) n += (r.get<uint16_t>(kOut + 28 * image + 8) >> 2 * k & 3) == 3; return n; };
    const auto top = [&](uint32_t image) { return r.get<uint16_t>(kOut + 28 * image + 4) >> 11 & 7; };
    CHECK(empties(0) == 6 && top(0) == 6);
    CHECK(empties(1) == 0 && top(1) == 0);
    CHECK(empties(2) == 8 && top(2) == 0);
    CHECK(empties(3) == 0 && top(3) == 0);
    CHECK(empties(4) == 0 && top(4) == 0);
    CHECK(empties(5) == 6 && top(5) == 6);                                                     // no mm register, no change
    r.guest.ctx.fcw = 0x027F;
}

void registers(Run& r) {
    for (uint32_t n = 0; n < 48; ++n) r.put(kIn + 4 * n, 0x01010101u * n);
    r.call("turn", {kIn});
    for (uint32_t n = 0; n < 48; ++n) CHECK_EQ(r.get<uint32_t>(kIn + 4 * n), 0x01010101u * (n < 32 ? (n + 28) % 32 : 32 + (n - 32 + 14) % 16));
}

void chips(Run& r) {
    Chip& c = r.chip;
    for (uint32_t n = 0; n < 64; ++n) c.registers[n] = 0x11111111u * (n + 1);
    r.call("chip", {kChip});
    const auto at = [&](uint32_t offset) { return c.registers[offset / 4]; };
    for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(at(0x20 + 4 * n), at(4 * n));
    CHECK(at(0x30) == at(4) && at(0x34) == at(8));
    CHECK(at(0x38) == at(8) && at(0x3C) == at(4));
    CHECK(at(0x40) == at(8) && at(0x44) == at(12));
    CHECK_EQ(at(0x48), (0x11111111u * 0x13 & 0xFF000000u) | (at(4) & 0x00FFFFFFu));
    CHECK(c.words_read == 4 + 2 + 1 + 4 && c.words_written == 4 + 2 + 1 + 1 + 2 && c.bytes_written == 3 && c.other == 0);
}

}  // namespace

void run_programs(Run& r) {
    transposes(r);
    transforms(r);
    normals(r);
    selects(r);
    orders(r);
    modes(r);
    mixes(r);
    pictures(r);
    media(r);
    registers(r);
    chips(r);
}

}  // namespace simd_test
