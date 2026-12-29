// Around a fragment program: what it reads as inputs, and what the console does with the pixel afterwards.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {

FragmentProgram copy(uint32_t input) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), f_in(input)).end();
    return f;
}
void place(FragmentRun& r, const Vec4& v) { r.in.builtins[nue::legacy::spirv::BiFragCoord] = bits(v); }
void front(FragmentRun& r, bool is) { r.in.builtins[nue::legacy::spirv::BiFrontFacing] = {is, 0, 0, 0}; }

// The word after OpDecorate <id> that a module has for the input at a location.
bool decorated(const TranslatedShader& shader, uint32_t location, uint32_t decoration) {
    using namespace nue::legacy::spirv;
    uint32_t variable = 0;
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 5; i < shader.spirv.size(); i += shader.spirv[i] >> 16) {
            if ((shader.spirv[i] & 0xFFFF) != OpDecorate) continue;
            if (pass == 0 && shader.spirv[i + 2] == DecLocation && shader.spirv[i + 3] == location && !variable) variable = shader.spirv[i + 1];
            if (pass == 1 && shader.spirv[i + 1] == variable && shader.spirv[i + 2] == decoration) return true;
        }
    return false;
}

}  // namespace

TEST_CASE(the_pixel_s_place) {
    FragmentRun r;
    place(r, {10.5f, 20.5f, 0.75f, 0.5f});
    const float window[4] = {0.5f, -1, 0, 480};
    std::copy(window, window + 4, r.uniforms.window);
    CHECK(r.run(copy(fp::WPOS)));
    CHECK_VEC(r.color(), {5.25f, 459.5f, 0.75f, 0.5f});
}

TEST_CASE(colours) {
    for (const bool is_front : {true, false}) {
        FragmentRun r;
        r.input(kVaryingFrontColor, {0.5f, 2, -1, 1});
        r.input(kVaryingBackColor, {0.25f, 0.125f, 0, 1});
        front(r, is_front);
        CHECK(r.run(copy(fp::COL0)));
        CHECK_VEC(r.color(), {0.5f, 1, 0, 1});                                 // one sided: the same from both; between 0 and 1
        CHECK(!decorated(r.shader, kVaryingFrontColor, nue::legacy::spirv::DecFlat));
        r.key.two_sided = 1;
        r.key.flat = true;
        CHECK(r.run(copy(fp::COL0)));
        CHECK_VEC_OF("two sided", r.color(), is_front ? (Vec4{0.5f, 1, 0, 1}) : (Vec4{0.25f, 0.125f, 0, 1}));
        CHECK(decorated(r.shader, kVaryingFrontColor, nue::legacy::spirv::DecFlat) && decorated(r.shader, kVaryingBackColor, nue::legacy::spirv::DecFlat));
        CHECK(r.run(copy(fp::FACING)));
        CHECK_EQ(r.color()[0], is_front ? 1.0f : -1.0f);
    }
    FragmentRun r;
    r.input(kVaryingFrontColor + 1, {0.1f, 0.2f, 0.3f, 0.4f});
    CHECK(r.run(copy(fp::COL1)));
    CHECK_VEC(r.color(), {0.1f, 0.2f, 0.3f, 0.4f});
}

TEST_CASE(fog) {
    const auto factor = [](uint32_t mode, float p0, float p1, float distance) {
        FragmentRun r;
        r.key.fog = mode;
        r.uniforms.fog[0] = p0;
        r.uniforms.fog[1] = p1;
        r.input(kVaryingFog, {distance, 0, 0, 0});
        CHECK(r.run(copy(fp::FOGC)));
        CHECK(r.color()[0] == distance && r.color()[2] == 0 && r.color()[3] == 0);
        return double(r.color()[1]);
    };
    // As OpenGL's drivers set the registers: a line from `near` to `far`, and a density.
    const float near_by = 10, far_off = 50, density = 0.02f;
    CHECK_NEAR(factor(0x2601, 1 + far_off / (far_off - near_by), -1 / (far_off - near_by), 20), 0.75, 1e-5);
    CHECK_NEAR(factor(0x2601, 1 + far_off / (far_off - near_by), -1 / (far_off - near_by), 5), 1, 1e-5);
    CHECK_NEAR(factor(0x2601, 1 + far_off / (far_off - near_by), -1 / (far_off - near_by), 60), 0, 1e-5);
    CHECK_NEAR(factor(0x0804, 1 + far_off / (far_off - near_by), -1 / (far_off - near_by), -20), 0.75, 1e-5);
    CHECK_NEAR(factor(0x0800, 1.5f, -density / 11.084f, 20), std::exp(-0.4), 1e-5);
    CHECK_NEAR(factor(0x0802, 1.5f, -density / 11.084f, -20), std::exp(-0.4), 1e-5);
    CHECK_NEAR(factor(0x0801, 1.5f, -density / 4.709f, 20), std::exp(-0.16), 1e-5);
    CHECK_NEAR(factor(0x0803, 1.5f, -density / 4.709f, -20), std::exp(-0.16), 1e-5);
    CHECK_NEAR(factor(0, 5, 5, 20), 1, 0);
    FragmentKey key;
    FragmentSource source;
    key.fog = 0x1234;
    CHECK(scan_fragment_program(copy(fp::FOGC).bytes(), source, key.program));
    CHECK_STR(translate_fragment(key, source).error.c_str(), "fragment program: fog mode 4660");
}

TEST_CASE(coordinates) {
    {
        FragmentRun r;
        r.tex(9, {1, 2, 3, 4});
        CHECK(r.run(copy(fp::TEX0 + 9)));
        CHECK_VEC(r.color(), {1, 2, 3, 4});
    }
    {
        FragmentRun r;                                                         // without the division by the interpolated 1/w
        r.tex(1, {1, 2, 3, 4});
        place(r, {0.5f, 0.5f, 0, 0.25f});
        FragmentProgram f;
        f.op(fp::MOV, R(0), f_in(fp::TEX0 + 1)).flat().end();
        CHECK(r.run(f));
        CHECK_VEC(r.color(), {0.25f, 0.5f, 0.75f, 1});
        r.key.plane_coordinates = 1u << 1;
        CHECK(r.run(copy(fp::TEX0 + 1)));
        CHECK_VEC(r.color(), {1, 2, 0, 4});
        r.key.centroid = 1u << 1;
        CHECK(r.run(copy(fp::TEX0 + 1)));
        CHECK(decorated(r.shader, kVaryingCoordinate + 1, nue::legacy::spirv::DecCentroid));
    }
    for (uint32_t n = 0; n < 2; ++n) {                                         // a point: coordinate 0 runs over it, 1 stays the vertex's
        FragmentRun r;
        r.tex(n, {9, 8, 7, 6});
        r.in.builtins[nue::legacy::spirv::BiPointCoord] = {bits(0.25f), bits(0.75f), 0, 0};
        r.key.point_sprites = 1 | 1u << 8;
        CHECK(r.run(copy(fp::TEX0 + n)));
        if (n == 0) CHECK_VEC(r.color(), {0.25f, 0.75f, 1, 0});
        else CHECK_VEC(r.color(), {9, 8, 7, 6});
    }
}

TEST_CASE(alpha_test) {
    // 0x200: never, less, equal, less or equal, greater, not equal, greater or equal, always.
    const bool stays[8][3] = {{false, false, false}, {true, false, false}, {false, true, false}, {true, true, false}, {false, false, true}, {true, false, true}, {false, true, true}, {true, true, true}};
    const float alphas[3] = {0.25f, 0.5f, 0.75f};
    for (uint32_t i = 0; i < 8; ++i)
        for (uint32_t a = 0; a < 3; ++a) {
            FragmentRun r;
            r.tex(0, {1, 1, 1, alphas[a]});
            r.uniforms.alpha_reference = 0.5f;
            r.key.alpha_test = 0x200 + i;
            CHECK(r.run(copy(fp::TEX0)));
            CHECK_EQ(r.in.discarded, !stays[i][a]);
        }
    for (const uint32_t bytes : {0u, kAlphaBytes}) {                           // 127.6 / 255 is 128 in a target of bytes
        FragmentRun r;
        r.tex(0, {1, 1, 1, 127.6f / 255});
        r.uniforms.alpha_reference = 128 / 255.0f;
        r.key.alpha_test = 0x202 | bytes;
        CHECK(r.run(copy(fp::TEX0)));
        CHECK_EQ(r.in.discarded, bytes == 0);
    }
    FragmentRun r;                                                             // of the first colour, even when it goes nowhere
    r.key.targets = 0;
    r.key.alpha_test = 0x204;
    r.uniforms.alpha_reference = 0.5f;
    r.tex(0, {1, 1, 1, 0.25f});
    CHECK(r.run(copy(fp::TEX0)));
    CHECK(r.in.discarded && r.in.outputs.empty() && r.shader.color_outputs == 0);
}

TEST_CASE(planes_checked_here) {
    for (uint32_t n = 0; n < 6; ++n) {
        FragmentRun r;
        Vec4 fog{0, 1, 1, 1}, rest{1, 1, 1, 1};
        (n < 3 ? fog[1 + n] : rest[n - 3]) = -0.5f;
        r.input(kVaryingFog, fog);
        r.input(kVaryingClip, rest);
        r.key.clip_planes = 1u << n;
        CHECK(r.run(copy(fp::TEX0)));
        CHECK(r.in.discarded);
        r.key.clip_planes = 63u & ~(1u << n);
        CHECK(r.run(copy(fp::TEX0)));
        CHECK(!r.in.discarded);
    }
}

TEST_CASE(srgb) {
    FragmentRun r;
    r.key.srgb = true;
    r.tex(0, {0.5f, 0.002f, 2, 0.5f});
    CHECK(r.run(copy(fp::TEX0)));
    CHECK_VEC(r.color(), {0.7353569f, 0.02584f, 1, 0.5f});
}

// The constants of another program: the translation says so instead of reading them.
TEST_CASE(a_source_that_does_not_fit) {
    FragmentProgram f;
    f.op(fp::MOV, R(0), k(1)).end();
    FragmentKey key;
    FragmentSource source;
    CHECK(scan_fragment_program(f.bytes(), source, key.program));
    source.constant_offsets.clear();
    CHECK_STR(translate_fragment(key, source).error.c_str(), "fragment program: the places of the constants are those of another program");
}

TEST_MAIN_BEGIN
RUN(the_pixel_s_place);
RUN(colours);
RUN(fog);
RUN(coordinates);
RUN(alpha_test);
RUN(planes_checked_here);
RUN(srgb);
RUN(a_source_that_does_not_fit);
TEST_MAIN_END
