// The words of a stage as a sampler of the renderer.
#include "test_texture_scene.hpp"

using namespace xbox_test;

namespace {
constexpr uint32_t kPoint = 0, kLinearLevels = 1, kMagnify = 4, kMinify = 0x10, kAnisotropic = 0x40;    // the bits of D3D11_FILTER
d3d::SamplerDesc sampler(const StageWords& words) {
    gfx::KelvinState s;
    words.put(s, 2);
    return tex::sampler_of(s, 2);
}
constexpr uint32_t filters(uint32_t smaller, uint32_t larger, uint32_t bias = 0) { return smaller << 16 | larger << 24 | bias; }
bool near_to(const std::array<float, 4>& a, float r, float g, float b, float alpha) {
    const float want[4] = {r, g, b, alpha};
    for (uint32_t n = 0; n < 4; ++n) if (a[n] < want[n] - 1e-4f || a[n] > want[n] + 1e-4f) { std::printf("  %g %g %g %g\n", a[0], a[1], a[2], a[3]); return false; }
    return true;
}
}  // namespace

TEST_CASE(filter_codes) {
    // The code to make smaller, the bits it gives, and whether it takes levels; the code to enlarge is the nearest texel.
    struct Row { uint32_t code, bits; bool levels; };
    for (const Row& r : {Row{1, kPoint, false}, Row{2, kMinify, false}, Row{3, kPoint, true}, Row{4, kMinify, true}, Row{5, kLinearLevels, true}, Row{6, kMinify | kLinearLevels, true}, Row{7, kMinify, false}}) {
        const d3d::SamplerDesc d = sampler({.levels = 4, .filter = filters(r.code, 1)});
        CHECK_EQ(d.filter, r.bits);
        CHECK_EQ(d.max_lod > 1, r.levels);
        CHECK(d.max_anisotropy == 1 && d.comparison == d3d::Comparison::Never);
        CHECK_EQ(sampler({.levels = 4, .filter = filters(r.code, 2)}).filter, r.bits | kMagnify);
        CHECK_EQ(sampler({.levels = 4, .filter = filters(r.code, 4)}).filter, r.bits | kMagnify);       // the kernel is a linear filter here
    }
}
TEST_CASE(levels) {
    const StageWords words{.levels = 5, .filter = filters(6, 2), .least = 0x180, .most = 0x340};
    d3d::SamplerDesc d = sampler(words);
    CHECK_NEAR(d.min_lod, 1.5, 0);
    CHECK_NEAR(d.max_lod, 3.25, 0);
    CHECK_NEAR(d.mip_bias, 0, 0);
    StageWords biased = words;
    biased.filter |= 0x0180;
    CHECK_NEAR(sampler(biased).mip_bias, 1.5, 0);
    biased.filter = filters(6, 2, 0x1F80);                          // 5.8 with a sign
    CHECK_NEAR(sampler(biased).mip_bias, -0.5, 0);
    biased.filter = filters(6, 2, 0x1000);
    CHECK_NEAR(sampler(biased).mip_bias, -16, 0);

    // One level, or a clamp at 0, or a format in rows: level 0, and still a filter for each direction.
    StageWords one = words, clamped = words, in_rows = words;
    one.levels = 1;
    clamped.least = clamped.most = 0;
    in_rows.number = 0x12;
    in_rows.width = in_rows.height = 64;
    in_rows.pitch = 256;
    for (const StageWords& w : {one, clamped, in_rows}) { d = sampler(w); CHECK(d.min_lod == 0 && d.max_lod > 0 && d.max_lod < 0.5f && d.filter == (kMinify | kMagnify)); }
}
TEST_CASE(anisotropy) {
    for (uint32_t taps = 0; taps < 4; ++taps) {
        const d3d::SamplerDesc d = sampler({.taps = taps});
        CHECK_EQ(d.max_anisotropy, 1u << taps);
        CHECK_EQ(d.filter & kAnisotropic, taps ? kAnisotropic : 0u);
        CHECK_EQ(d.filter & kMinify, kMinify);
    }
    CHECK_EQ(sampler({.filter = filters(1, 1), .taps = 2}).filter, kAnisotropic);                       // measured: also with the nearest texel
}
TEST_CASE(address_modes) {
    const uint32_t want[6] = {1, 1, 2, 3, 4, 3};                    // of the codes 1 to 5; 5 is OpenGL's clamp
    for (uint32_t code = 1; code <= 5; ++code) {
        const uint32_t other = code % 5 + 1;
        const d3d::SamplerDesc d = sampler({.dimensions = 3, .modes = code | other << 8 | code << 16});
        CHECK(d.address_u == want[code] && d.address_v == want[other] && d.address_w == want[code]);
    }
    const uint32_t cylinder = 1u << 4 | 1u << 12 | 1u << 20 | 1u << 24;                                 // from which vertex to which: not the sampler's
    CHECK(sampler({.dimensions = 3, .modes = 0x010101 | cylinder}).address_u == 1 && sampler({.modes = 0x020202 | cylinder}).address_v == 2);
    CHECK_EQ(sampler({.modes = 0x040202}).address_w, 3u);           // a flat texture has no third coordinate
    const d3d::SamplerDesc cube = sampler({.cube = true, .modes = 0x010101});
    CHECK(cube.address_u == 3 && cube.address_v == 3 && cube.address_w == 3);
}
TEST_CASE(border_colors) {
    const uint32_t border = 0x040404;
    CHECK(near_to(sampler({.modes = border, .border_color = 0x80FF4000}).border, 1, 64 / 255.0f, 0, 128 / 255.0f));
    CHECK(near_to(sampler({.modes = 0x010101, .border_color = 0x80FF4000}).border, 0, 0, 0, 0));        // nobody reads it, so it makes no sampler of its own
    // Signed channels arrive with their highest bit inverted, and so does the border.
    CHECK(near_to(sampler({.filter = filters(2, 2) | 15u << 28, .modes = border, .border_color = 0x80FF4000}).border, 127 / 255.0f, 192 / 255.0f, 128 / 255.0f, 0));
    // Two numbers of 16 bits: the shader takes their bytes apart again.
    CHECK(near_to(sampler({.number = 0x33, .modes = border, .border_color = 0x12345678}).border, 0x5678 / 65535.0f, 0x1234 / 65535.0f, 0, 1));
    CHECK(near_to(sampler({.number = 0x32, .modes = border, .border_color = 0x12345678}).border, 0x5678 / 65535.0f, 0, 0, 1));
    CHECK(near_to(sampler({.number = 0x2A, .modes = border, .border_color = 0xFFFFFFFF}).border, 1, 0, 0, 1));
}
TEST_CASE(depths) {                                                 // the shader compares four texels and filters the answers
    for (const uint32_t number : {0x2Au, 0x2Eu, 0x31u}) {
        const d3d::SamplerDesc d = sampler({.number = number, .levels = 4, .width = 8, .height = 8, .pitch = 64, .filter = filters(6, 2, 0x100), .taps = 2});
        CHECK(d.filter == kPoint && d.max_anisotropy == 1 && d.max_lod < 0.5f && d.mip_bias == 0);
    }
}

TEST_CASE(no_duplicates) {
    CountingGpu gpu;
    gfx::Ids ids;
    {
        tex::Samplers all(gpu, ids);
        d3d::SamplerDesc a, b;
        b.mip_bias = 0.5f;
        const d3d::SamplerId first = all.get(a), second = all.get(b);
        CHECK(first && second && first != second && all.get(a) == first && all.count() == 2);
        CHECK(gpu.samplers.at(second.id).mip_bias == 0.5f);
        // A colour that changes with every draw makes a sampler each time. Only those of the last frame stay when there are too many.
        for (uint32_t n = 0; n < tex::Samplers::kMost + 10; ++n) { b.border[0] = float(n + 1); all.get(b); }
        all.end_frame();
        CHECK(all.count() == tex::Samplers::kMost + 12);            // this frame's draws may still have them
        CHECK(all.get(a) == first);
        all.end_frame();
        CHECK(all.count() == 1 && gpu.samplers.size() == 1 && all.get(a) == first);
    }
    CHECK(gpu.samplers.empty());
}

TEST_MAIN_BEGIN
    RUN(filter_codes);
    RUN(levels);
    RUN(anisotropy);
    RUN(address_modes);
    RUN(border_colors);
    RUN(depths);
    RUN(no_duplicates);
TEST_MAIN_END
