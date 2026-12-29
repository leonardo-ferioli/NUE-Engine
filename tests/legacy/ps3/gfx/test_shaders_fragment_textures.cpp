// Texture lookups: coordinates, level, gradients, comparisons, and what is done to the texel afterwards.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {

// Runs one lookup and keeps what the texture was asked.
struct Lookup {
    FragmentRun r;
    SampleRequest asked;
    Vec4 texel{0.25f, 0.5f, 0.75f, 1};
    Vec4 color{};

    explicit Lookup(uint8_t texture_class = 0, uint32_t unit = 0) {
        r.key.textures[unit] = texture_class;
        r.tex(0, {0.5f, 0.25f, 0.75f, 2});
        r.tex(1, {3, 4, 5, 6});
        r.tex(2, {0.1f, 0.2f, 0.3f, 0.4f});
        r.sampler([this](const SampleRequest& q) { asked = q; return texel; });
    }
    Lookup(const Lookup&) = delete;
    bool operator()(uint32_t op, uint32_t unit = 0, const std::function<void(FragmentProgram&)>& more = {}) {
        FragmentProgram f;
        for (uint32_t i = 0; i < 3; ++i) f.op(fp::MOV, R(i + 1), f_in(fp::TEX0 + i));
        f.op(op, R(0), R(1), R(2), R(3)).unit(unit);
        if (more) more(f);
        f.end();
        const bool good = r.run(f);
        color = r.color();
        return good;
    }
};

}  // namespace

TEST_CASE(plain_and_projected) {
    Lookup a(0, 5);
    CHECK(a(fp::TEX, 5));
    CHECK_VEC(a.color, {0.25f, 0.5f, 0.75f, 1});
    CHECK(a.asked.at[0] == 0.5f && a.asked.at[1] == 0.25f && a.asked.dimension == 1 && !a.asked.has_lod && !a.asked.compare && !a.asked.has_gradient);
    CHECK_EQ(a.asked.texture, binding_of(a.r.shader, BindingKind::Texture, 5));
    CHECK_EQ(a.asked.sampler, binding_of(a.r.shader, BindingKind::Sampler, 5));
    Lookup b;
    CHECK(b(fp::TXP));
    CHECK(b.asked.at[0] == 0.25f && b.asked.at[1] == 0.125f);
}

TEST_CASE(dimensions) {
    using nue::d3d11x::dxbc::ResourceDim;
    const struct { uint8_t kind; uint32_t dimension; ResourceDim dim; } kinds[] = {
        {kTexture2D, 1, ResourceDim::Texture2D}, {kTexture1D, 0, ResourceDim::Texture1D}, {kTextureCube, 3, ResourceDim::TextureCube}, {kTexture3D, 2, ResourceDim::Texture3D},
    };
    for (const auto& k : kinds) {
        Lookup a(k.kind);
        CHECK(a(fp::TEX));
        CHECK_EQ(a.asked.dimension, k.dimension);
        CHECK_EQ(a.asked.at[0], 0.5f);
        if (k.dimension >= 2) CHECK_EQ(a.asked.at[2], 0.75f);
        for (const auto& b : a.r.shader.bindings) if (b.kind == BindingKind::Texture) CHECK(b.dim == k.dim && !b.comparison);
    }
}

TEST_CASE(level_bias_gradients) {
    Lookup a;
    CHECK(a(fp::TXL));
    CHECK(a.asked.has_lod && a.asked.lod == 3);
    Lookup b;
    CHECK(b(fp::TXB));
    CHECK(!b.asked.has_lod && b.asked.bias == 3);
    Lookup c1(kTextureTexels);
    c1.r.uniforms.units[0].scale[0] = 0.5f;
    c1.r.uniforms.units[0].scale[1] = 0.25f;
    CHECK(c1(fp::TXD));
    CHECK(c1.asked.has_gradient);
    CHECK_NEAR(c1.asked.at[0], 0.25, 1e-6);
    CHECK_NEAR(c1.asked.at[1], 0.0625, 1e-6);
    CHECK_NEAR(c1.asked.dx[0], 1.5, 1e-6);                                     // texels too
    CHECK_NEAR(c1.asked.dx[1], 1.0, 1e-6);
    CHECK_NEAR(c1.asked.dy[0], 0.05, 1e-6);
    CHECK_NEAR(c1.asked.dy[1], 0.05, 1e-6);
}

TEST_CASE(moved_coordinates) {
    Lookup a;
    CHECK(a(fp::TEXBEM));
    CHECK_NEAR(a.asked.at[0], 0.5 + 3 * 0.1 + 4 * 0.2, 1e-5);
    CHECK_NEAR(a.asked.at[1], 0.25 + 3 * 0.3 + 4 * 0.4, 1e-5);
    Lookup b;
    CHECK(b(fp::TXPBEM));
    CHECK_NEAR(b.asked.at[0], (0.5 + 3 * 0.1 + 4 * 0.2) / 2, 1e-5);
}

TEST_CASE(shadows) {
    Lookup a(kTextureCompare, 3);
    a.texel = {0.625f, 9, 9, 9};
    CHECK(a(fp::TEX, 3));
    CHECK(a.asked.compare && a.asked.reference == 0.75f);
    CHECK_VEC(a.color, {0.625f, 0.625f, 0.625f, 0.625f});
    for (const auto& b : a.r.shader.bindings) if (b.kind != BindingKind::ConstantBuffer) CHECK(b.comparison && b.slot == 3);
    Lookup b(kTextureCompare);
    CHECK(b(fp::TXP));
    CHECK_EQ(b.asked.reference, 0.375f);
    Lookup high(kTextureCompare);
    high.r.tex(0, {0.5f, 0.5f, 7, 1});
    CHECK(high(fp::TEX));
    CHECK_EQ(high.asked.reference, 1.0f);                                      // the depths of a texture go no further
    Lookup cube(kTextureCompare | kTextureCube);
    cube.r.tex(0, {0.5f, 0.5f, 7, 0.125f});
    CHECK(cube(fp::TEX));
    CHECK(cube.asked.at[2] == 7 && cube.asked.reference == 0.125f);
}

TEST_CASE(the_result) {
    Lookup a;
    CHECK(a(fp::TEX, 0, [](FragmentProgram& f) { f.bx2(); }));
    CHECK_VEC(a.color, {-0.5f, 0, 0.5f, 1});
    Lookup b;
    CHECK(b(fp::TEX, 0, [](FragmentProgram& f) { f.scale(fp::Times4).sat(); }));
    CHECK_VEC(b.color, {1, 1, 1, 1});
}

TEST_CASE(remapped) {
    // For a, r, g, b in turn: where from (0 a, 1 r, 2 g, 3 b) and how (0 zero, 1 one, 2 from there).
    const auto word = [](std::array<uint32_t, 4> from, std::array<uint32_t, 4> how) {
        uint32_t w = 0;
        for (uint32_t i = 0; i < 4; ++i) w |= from[i] << (i * 2) | how[i] << (8 + i * 2);
        return w;
    };
    CHECK_EQ(word({0, 1, 2, 3}, {2, 2, 2, 2}), 0xAAE4u);
    const struct { uint32_t control; Vec4 want; } cases[] = {
        {0xAAE4, {0.25f, 0.5f, 0.75f, 1}}, {word({3, 2, 1, 0}, {2, 2, 2, 2}), {0.5f, 0.25f, 1, 0.75f}}, {word({0, 1, 2, 3}, {1, 0, 2, 1}), {0, 0.5f, 1, 1}},
        {word({1, 1, 1, 1}, {2, 2, 2, 2}), {0.25f, 0.25f, 0.25f, 0.25f}},
    };
    for (const auto& one : cases) {
        Lookup a(kTextureRemap, 7);
        a.r.uniforms.units[7].control = one.control;
        CHECK(a(fp::TEX, 7));
        CHECK_VEC_OF("remap " + std::to_string(one.control), a.color, one.want);
    }
}

TEST_CASE(gamma_and_signs) {
    Lookup a(kTextureConvert);
    a.texel = {0.5f, 0.5f, 0.02f, 0.5f};
    a.r.uniforms.units[0].control = 0xAAE4 | 5u << 20 | 10u << 24;             // r and b encoded; g and a are signed
    CHECK(a(fp::TEX));
    CHECK_VEC(a.color, {0.21404114f, 0, 0.02f / 12.92f, 0});
}

TEST_CASE(texels_without_alpha) {
    Lookup a(kTextureAlphaKill);
    CHECK(a(fp::TEX));
    CHECK(!a.r.in.discarded);
    a.texel[3] = 0;
    CHECK(a(fp::TEX));
    CHECK(a.r.in.discarded);
}

TEST_CASE(the_bytes_of_a_depth) {
    Lookup a(kTextureDepthBytes);
    const uint32_t depth = 0xAB12CD;
    a.texel = {float(depth / 16777215.0), 0, 0, 1};
    CHECK(a(fp::TEX));
    CHECK_VEC(a.color, {0x12 / 255.0f, 0xCD / 255.0f, 0, 0xAB / 255.0f});
    a.texel[0] = 1;
    CHECK(a(fp::TEX));
    CHECK_VEC(a.color, {1, 1, 0, 1});
}

TEST_MAIN_BEGIN
RUN(plain_and_projected);
RUN(dimensions);
RUN(level_bias_gradients);
RUN(moved_coordinates);
RUN(shadows);
RUN(the_result);
RUN(remapped);
RUN(gamma_and_signs);
RUN(texels_without_alpha);
RUN(the_bytes_of_a_depth);
TEST_MAIN_END
