// Descriptors read from words, and formats: the sizes the renderer knows must be those of the bits.
#include "nue_test.h"

#include "nue_legacy/ps4/gfx/descriptors.hpp"

using namespace nue::legacy::ps4::gpu;
using nue::d3d11x::Format;

TEST_CASE(buffer) {
    const uint32_t w[4] = {0x89ABCD00, 0x00100000 | 0x12, 1000, 4 | 5 << 3 | 6 << 6 | 1 << 9 | 7u << 12 | 13u << 15};
    const BufferDescriptor d = read_buffer(w);
    CHECK_EQ(d.address, 0x1289ABCD00ull);
    CHECK_EQ(d.stride, 16);
    CHECK_EQ(d.bytes(), 16000);
    CHECK(d.swizzle[0] == Swizzle::X && d.swizzle[2] == Swizzle::Z && d.swizzle[3] == Swizzle::One);
    CHECK(format_of(d.data_format, d.number_format) == Format::R32G32B32_FLOAT);
}
TEST_CASE(texture) {
    const uint32_t w[8] = {0x00345678, 0x12 | 10u << 20 | 9u << 26, 1919 | 1079u << 14, 6 | 5 << 3 | 4 << 6 | 7 << 9 | 3u << 16 | 14u << 20 | 9u << 28, 1919u << 13, 0, 0, 0};
    const TextureDescriptor d = read_texture(w);
    CHECK_EQ(d.address, 0x1200345678ull << 8 & ((1ull << 40) - 1));
    CHECK_EQ(d.width, 1920);
    CHECK_EQ(d.height, 1080);
    CHECK_EQ(d.pitch, 1920);
    CHECK_EQ(d.last_level, 3);
    CHECK_EQ(d.tile_mode, 14);
    CHECK(d.type == TextureType::Color2D && d.swizzle[0] == Swizzle::Z && d.swizzle[3] == Swizzle::W);
    CHECK(format_of(d.data_format, d.number_format) == Format::R8G8B8A8_UNORM_SRGB);
}
TEST_CASE(sampler) {
    uint32_t border = 0;
    const uint32_t trilinear[4] = {2 | 2 << 3 | 2 << 6, 0xFFFu << 12, 1u << 20 | 1u << 22 | 2u << 26, 2u << 30};
    auto d = read_sampler(trilinear, border);
    CHECK_EQ(d.filter, 0x15);
    CHECK_EQ(d.address_u, 3);
    CHECK(d.border[0] == 1 && border == ~0u);
    const uint32_t shadow[4] = {6 | 6 << 3 | 6 << 6 | 3u << 12, 0, (0x3F00u) | 1u << 20 | 1u << 22 | 1u << 26, 3u << 30 | 5};
    d = read_sampler(shadow, border);
    CHECK_EQ(d.filter, 0x94);
    CHECK(d.comparison == nue::d3d11x::Comparison::LessEqual);
    CHECK_NEAR(d.mip_bias, -1.0, 0);
    CHECK_EQ(border, 5);
}
TEST_CASE(formats) {
    static const struct { uint8_t data, number; uint32_t bytes; } kSizes[] = {{1, 0, 1}, {2, 7, 2}, {3, 0, 2}, {4, 7, 4}, {5, 7, 4}, {6, 7, 4}, {9, 0, 4}, {10, 0, 4}, {11, 7, 8}, {12, 7, 8}, {14, 7, 16}, {35, 0, 8}, {37, 9, 16}, {41, 0, 16}};
    for (const auto& s : kSizes) CHECK_EQ(nue::d3d11x::format_info(format_of(s.data, s.number)).bytes, s.bytes);
    CHECK(format_of(63, 0) == Format::Unknown);
}

TEST_MAIN_BEGIN
    RUN(buffer);
    RUN(texture);
    RUN(sampler);
    RUN(formats);
TEST_MAIN_END
