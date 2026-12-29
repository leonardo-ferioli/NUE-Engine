// The table of the colour formats, and what becomes of the texels of each one: corners of every channel, and values that show in which order the channels stand.
#include "nue_test.h"
#include "fragment/texture_view.hpp"
#include "texture/convert.hpp"

#include <cmath>
#include <set>
#include <vector>

using namespace nue::legacy::xbox::gfx;
using namespace nue::legacy::xbox::gfx::tex;

namespace {

const std::set<uint32_t> kUnknown = {0x08, 0x09, 0x0A, 0x0D, 0x14, 0x15, 0x18, 0x21, 0x22, 0x23, 0x26};
const std::set<uint32_t> kCompressed = {0x0C, 0x0E, 0x0F};

struct Case {
    std::vector<uint32_t> numbers;                                  // the formats: in Morton order and in rows
    std::vector<uint32_t> in;                                       // words of a texel; of two for the formats in pairs
    std::vector<uint32_t> out;                                      // of the renderer's texels
};
const std::vector<Case> kCases = {
    {{0x00, 0x13}, {0x00, 0xFF, 0x80}, {0xFF000000, 0xFFFFFFFF, 0xFF808080}},                                                                   // Y8
    {{0x01, 0x1B}, {0x00, 0xFF, 0x80}, {0x00000000, 0xFFFFFFFF, 0x80808080}},                                                                   // AY8
    {{0x19, 0x1F}, {0x00, 0xFF, 0x80}, {0x00FFFFFF, 0xFFFFFFFF, 0x80FFFFFF}},                                                                   // A8
    {{0x1A, 0x20}, {0x0000, 0xFF00, 0x00FF, 0x1234}, {0x00000000, 0xFF000000, 0x00FFFFFF, 0x12343434}},                                         // A8Y8
    {{0x28, 0x17}, {0x0000, 0xFF00, 0x00FF, 0x1234}, {0x00000000, 0xFF00FF00, 0x00FF00FF, 0x12341234}},                                         // G8B8
    {{0x29, 0x16}, {0x0000, 0xFF00, 0x00FF, 0x1234}, {0x00000000, 0xFFFF0000, 0x0000FFFF, 0x12123434}},                                         // R8B8
    {{0x02, 0x10}, {0x0000, 0xFFFF, 0x8000, 0x7C00, 0x03E0, 0x001F, 0x8421, 0x4210}, {0, 0xFFFFFFFF, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF080808, 0x00848484}},     // A1R5G5B5
    {{0x03, 0x1C}, {0x0000, 0xFFFF, 0x7C00, 0x4210}, {0xFF000000, 0xFFFFFFFF, 0xFFFF0000, 0xFF848484}},                                         // X1R5G5B5
    {{0x04, 0x1D}, {0x0000, 0xFFFF, 0xF000, 0x1234}, {0x00000000, 0xFFFFFFFF, 0xFF000000, 0x11223344}},                                         // A4R4G4B4
    {{0x05, 0x11}, {0x0000, 0xFFFF, 0xF800, 0x07E0, 0x001F, 0x0821, 0x8410}, {0xFF000000, 0xFFFFFFFF, 0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFF080408, 0xFF848284}},                // R5G6B5
    {{0x27, 0x37}, {0x0000, 0xFFFF, 0xFC00, 0x03E0, 0x001F, 0x0421}, {0xFF000000, 0xFFFFFFFF, 0xFFFF0000, 0xFF00FF00, 0xFF0000FF, 0xFF040808}},                                    // R6G5B5
    {{0x38, 0x3D}, {0x0000, 0xFFFF, 0x0001, 0xF800, 0x07C0, 0x003E}, {0x00000000, 0xFFFFFFFF, 0xFF000000, 0x00FF0000, 0x0000FF00, 0x000000FF}},                                    // R5G5B5A1
    {{0x39, 0x3E}, {0x0000, 0xFFFF, 0x000F, 0x1234}, {0x00000000, 0xFFFFFFFF, 0xFF000000, 0x44112233}},                                         // R4G4B4A4
    {{0x06, 0x12}, {0x00000000, 0xFFFFFFFF, 0x12345678}, {0x00000000, 0xFFFFFFFF, 0x12345678}},                                                 // A8R8G8B8
    {{0x07, 0x1E}, {0x00000000, 0xFFFFFFFF, 0x12345678}, {0xFF000000, 0xFFFFFFFF, 0xFF345678}},                                                 // X8R8G8B8
    {{0x3A, 0x3F}, {0x00000000, 0xFFFFFFFF, 0x12345678}, {0x00000000, 0xFFFFFFFF, 0x12785634}},                                                 // A8B8G8R8
    {{0x3B, 0x40}, {0x00000000, 0xFFFFFFFF, 0x12345678}, {0x00000000, 0xFFFFFFFF, 0x78563412}},                                                 // B8G8R8A8
    {{0x3C, 0x41}, {0x00000000, 0xFFFFFFFF, 0x12345678}, {0x00000000, 0xFFFFFFFF, 0x78123456}},                                                 // R8G8B8A8
    {{0x0B}, {0x00, 0x01, 0xFF}, {0x10203040, 0x11213141, 0x0F1F2F3F}},                                                                         // the palette of the test
    {{0x24}, {0x40302010, 0x00FF00FF}, {0xFF102040, 0xFF302040, 0xFFFF0000, 0xFFFF0000}},                                                       // Y Cb Y Cr by address
    {{0x25}, {0x30401020, 0xFF00FF00}, {0xFF102040, 0xFF302040, 0xFFFF0000, 0xFFFF0000}},                                                       // Cb Y Cr Y
    {{0x34}, {0x0FC0F03F, 0xFFFFFFFF}, {0xFFFF00FF, 0x000000FF, 0xFFFFFFFF, 0xFFFFFFFF}},
    {{0x32, 0x35}, {0x0000, 0xFFFF, 0x1234}, {0x0000, 0xFFFF, 0x1234}},                                                                         // Y16
    {{0x33, 0x36}, {0x00000000, 0xFFFFFFFF, 0x12345678}, {0x00000000, 0xFFFFFFFF, 0x12345678}},                                                 // YB16YA16
    {{0x2C, 0x30}, {0x0000, 0xFFFF, 0x1234}, {0x0000, 0xFFFF, 0x1234}},                                                                         // depth Y16
    // Depths that become floats, as their bits: 0, 1, 1/2 and a little (800000 of FFFFFF), whatever the stencil byte is.
    {{0x2A, 0x2E}, {0x00000000, 0xFFFFFF00, 0x000000FF, 0x80000055}, {0x00000000, 0x3F800000, 0x00000000, 0x3F000001}},
    {{0x2B, 0x2F}, {0x00000000, 0x000000FF}, {0x00000000, 0x00000000}},
    {{0x2D, 0x31}, {0x0000, 0xFFFF}, {0x00000000, 0x3F800000}},
};

std::vector<uint8_t> packed(const std::vector<uint32_t>& words, uint32_t bytes) {
    std::vector<uint8_t> out;
    for (const uint32_t w : words) for (uint32_t n = 0; n < bytes; ++n) out.push_back(uint8_t(w >> (8 * n)));
    return out;
}
uint32_t float_bits(float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return v;
}

}  // namespace

TEST_CASE(the_table) {
    std::set<uint32_t> checked;
    for (const Case& c : kCases) checked.insert(c.numbers.begin(), c.numbers.end());
    for (uint32_t n = 0; n < kColorFormats; ++n) {
        const ColorFormat& f = color_format(n);
        const bool ok = (f.layout == Layout::Unknown) == (kUnknown.count(n) != 0) && (f.layout == Layout::Compressed) == (kCompressed.count(n) != 0);
        if (!ok) std::printf("  format %02X\n", unsigned(n));
        CHECK(ok);
        CHECK(kUnknown.count(n) + kCompressed.count(n) + checked.count(n) == 1);    // each of the 66 is in one of the three lists
        CHECK(nue::d3d11x::format_info(f.becomes).bytes != 0);
        // What the shaders think of the same number. 3D and 3E are missing in fragment/texture_view.cpp's list of formats in rows.
        if (n != 0x3D && n != 0x3E) CHECK_EQ(frag::is_linear(n), f.layout == Layout::Linear);
        CHECK_EQ(frag::is_compressed(n), f.layout == Layout::Compressed);
        CHECK_EQ(frag::depth_maximum(n) > 0, is_depth(f.bits));
        KelvinState s;
        s.registers[kTextureFormat / 4] = n << 8 | 2 << 4 | 8;
        const frag::Texels texels = frag::texture_view(s, 0).texels;
        CHECK_EQ(texels == frag::Texels::Y16, f.bits == Bits::Y16);
        CHECK_EQ(texels == frag::Texels::YB16YA16, f.bits == Bits::YB16YA16);
        CHECK_EQ(texels == frag::Texels::DepthFloat, f.bits == Bits::DepthFloat16 || f.bits == Bits::DepthFloat24);
    }
    CHECK(color_format(0x42).layout == Layout::Unknown && color_format(0xFF).layout == Layout::Unknown);
}

TEST_CASE(texels) {
    uint32_t palette[256];
    for (uint32_t n = 0; n < 256; ++n) palette[n] = ((0x10 + n) & 0xFF) << 24 | ((0x20 + n) & 0xFF) << 16 | ((0x30 + n) & 0xFF) << 8 | ((0x40 + n) & 0xFF);
    for (const Case& c : kCases) for (const uint32_t number : c.numbers) {
        const ColorFormat& f = color_format(number);
        const uint32_t together = in_pairs(f.bits) ? 2 : 1, count = uint32_t(c.in.size()) * together, bytes = nue::d3d11x::format_info(f.becomes).bytes;
        CHECK_EQ(size_t(count), c.out.size());
        std::vector<uint8_t> in(1, 0xEE), out(1 + size_t(count) * bytes + 4, 0xEE);         // neither side at an even address
        const std::vector<uint8_t> words = packed(c.in, f.bytes * together);
        in.insert(in.end(), words.begin(), words.end());
        convert_row(f.bits, in.data() + 1, count, {palette, 0}, out.data() + 1);
        for (uint32_t n = 0; n < count; ++n) {
            uint32_t value = 0;
            std::memcpy(&value, out.data() + 1 + size_t(n) * bytes, bytes);
            if (value != c.out[n]) std::printf("  format %02X, texel %u: %08X, not %08X\n", unsigned(number), unsigned(n), unsigned(value), unsigned(c.out[n]));
            CHECK(value == c.out[n]);
        }
        CHECK(out[0] == 0xEE && out[1 + size_t(count) * bytes] == 0xEE);
    }
}

// A pair is whole in memory, but the picture may end in its middle.
TEST_CASE(half_a_pair) {
    const std::vector<uint8_t> in = packed({0x40302010, 0x80706050}, 4);
    uint32_t out[4] = {0, 0, 0, 0xEEEEEEEE};
    convert_row(Bits::YUY2, in.data(), 3, {}, reinterpret_cast<uint8_t*>(out));
    CHECK(out[0] == 0xFF102040 && out[1] == 0xFF302040 && out[2] == 0xFF506080 && out[3] == 0xEEEEEEEE);
}

// The highest bit of the channels that the state calls signed, also where the format has no such channel.
TEST_CASE(signs) {
    CHECK(flip_of(1) == 0x00800000 && flip_of(2) == 0x00008000 && flip_of(4) == 0x00000080 && flip_of(8) == 0x80000000 && flip_of(15) == 0x80808080);
    const std::vector<uint8_t> in = packed({0x00FF7F80}, 4);
    uint32_t out = 0;
    convert_row(Bits::A8R8G8B8, in.data(), 1, {nullptr, flip_of(15)}, reinterpret_cast<uint8_t*>(&out));
    CHECK(out == 0x807FFF00);
    convert_row(Bits::X8R8G8B8, in.data(), 1, {nullptr, flip_of(15)}, reinterpret_cast<uint8_t*>(&out));
    CHECK(out == 0x7F7FFF00);
    convert_row(Bits::A8R8G8B8, in.data(), 1, {nullptr, flip_of(2)}, reinterpret_cast<uint8_t*>(&out));
    CHECK(out == 0x00FFFF80);
    CHECK(same_bytes(Bits::A8R8G8B8, {}) && !same_bytes(Bits::A8R8G8B8, {nullptr, flip_of(1)}) && !same_bytes(Bits::X8R8G8B8, {}));
}

// The shader multiplies by the maximum and rounds: each of the 16777216 depths has to come back, or a comparison for equality fails.
TEST_CASE(depths_come_back) {
    uint32_t wrong = 0;
    for (uint32_t v = 0; v < (1u << 24); ++v) wrong += std::nearbyint(depth24(v) * frag::kDepthMaximum24) != float(v);
    CHECK_EQ(wrong, 0u);
}

TEST_CASE(floating_depths) {
    CHECK(depth_float16(0) == 0 && depth_float16(0xFFFF) == 1);
    CHECK_NEAR(depth_float16(0xF000) * 511.9375, 256.0, 1e-4);
    CHECK_NEAR(depth_float16(0x7000) * 511.9375, 1.0, 1e-6);
    CHECK_NEAR(depth_float16(1) * 511.9375, 0.0078125 * (1 + 1.0 / 4096), 1e-8);        // after 0 it begins at 1/128
    float last = -1;
    bool grows = true;
    for (uint32_t v = 0; v < 0x10000; ++v) { const float d = depth_float16(v); grows &= d > last; last = d; }
    CHECK(grows);

    CHECK(depth_float24(0) == 0);
    CHECK_NEAR(depth_float24(float_bits(1e30f) >> 7), 1.0, 1e-4);   // where Direct3D 8 puts the far plane
    CHECK_NEAR(depth_float24(float_bits(2.5e29f) >> 7), 0.25, 1e-4);
    for (const uint32_t v : {0xFF0000u, 0xFFFFFFu}) CHECK(std::isfinite(depth_float24(v)) && depth_float24(v) >= depth_float24(0xFEFFFF));
}

TEST_MAIN_BEGIN
    RUN(the_table);
    RUN(texels);
    RUN(half_a_pair);
    RUN(signs);
    RUN(depths_come_back);
    RUN(floating_depths);
TEST_MAIN_END
