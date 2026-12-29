// What lies between a stage's coordinates and its texture register: texels as coordinates, borders, signs, the colour key, alpha kill, depth comparison, the kernels.
#include "fragment/texture_view.hpp"
#include "fragment_eval.hpp"

using namespace xbox_test;
using namespace nue::legacy::xbox::gfx::frag;

namespace {

constexpr uint32_t kNearest = 1u << 16 | 1u << 24, kLinear = 2u << 16 | 2u << 24;

// Texels in rows, read by coordinates from 0 to 1 as a sampler with nearest filter and repeated edges does.
Scene::Texture grid(uint32_t width, uint32_t height, std::function<Vec4(uint32_t x, uint32_t y)> texel) {
    return [=](const Vec4& at, float) {
        const auto place = [](float v, uint32_t size) { return uint32_t(int64_t(std::floor(double(v) * size)) % int64_t(size) + size) % size; };
        return texel(place(at[0], width), place(at[1], height));
    };
}
Scene one_texture(uint32_t format = 6) {
    Scene scene;
    scene.stage(0, 1);
    scene.format(0, format);
    scene.show(T0);
    return scene;
}
// Of a register: (x + 1) / 2, all four channels, so that what is below 0 can be seen.
void show_signed(Scene& scene, uint32_t reg) {
    scene.combiner(0, words(reg | Signed, One, One, One), to(0, 0, R1, Halved), words(reg | Alpha | Signed, One, One, One), to(0, 0, R1, Halved));
    scene.show(R1);
}

}  // namespace

TEST_CASE(texels_as_coordinates) {
    Scene scene = one_texture(0x12);
    scene.set_stage(0, gfx::kTextureImageRect, 640u << 16 | 480);
    scene.coordinates(0, {320, 120, 0, 1});
    scene.run();
    CHECK_NEAR(scene.seen[0][0], 0.5f, 1e-6);
    CHECK_NEAR(scene.seen[0][1], 0.25f, 1e-6);
    scene.coordinates(0, {640, 240, 0, 2});                         // divided by q first
    scene.run();
    CHECK_NEAR(scene.seen[0][0], 0.5f, 1e-6);
    CHECK_NEAR(scene.seen[0][1], 0.25f, 1e-6);
}
// Sixteen texels with their border take 32; the picture begins at the fourth.
TEST_CASE(borders) {
    Scene scene = one_texture();
    scene.set_stage(0, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 1u << 16 | 4u << 20 | 1u << 24);
    scene.coordinates(0, {0, 0, 0, 1});
    scene.run();
    CHECK_NEAR(scene.seen[0][0], 4 / 32.0f, 1e-6);
    CHECK_NEAR(scene.seen[0][1], 4 / 16.0f, 1e-6);
    scene.coordinates(0, {1, 1, 0, 1});
    scene.run();
    CHECK_NEAR(scene.seen[0][0], 20 / 32.0f, 1e-6);
    CHECK_NEAR(scene.seen[0][1], 6 / 16.0f, 1e-6);
    CHECK_EQ(stored_size(scene.s, 0)[0], 32u);
    CHECK_EQ(stored_size(scene.s, 0)[1], 16u);
}

// Around each face of a cube too: s and t move as they do in a flat texture, and the face stays the same.
TEST_CASE(borders_of_cubes) {
    struct Face { unsigned axis; float sign; };
    // How a renderer finds the face of a direction, and where on it: the table of Direct3D, OpenGL and Vulkan.
    const auto direction_of = [](Face f, float s, float t) {
        const float across = 2 * s - 1, down = 2 * t - 1;
        if (f.axis == 0) return Vec4{f.sign, -down, -across * f.sign, 1};
        if (f.axis == 1) return Vec4{across, f.sign, down * f.sign, 1};
        return Vec4{across * f.sign, -down, f.sign, 1};
    };
    Scene scene;
    scene.name = "cube_border";
    scene.stage(0, 3);
    scene.set_stage(0, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 4u | 1u << 16 | 5u << 20 | 5u << 24);                            // 32 texels, 64 in memory
    for (unsigned axis = 0; axis < 3; ++axis) {
        for (const float sign : {1.0f, -1.0f}) {
            for (const float s : {0.02f, 0.25f, 0.5f, 0.98f}) {
                for (const float t : {0.03f, 0.5f, 0.75f}) {
                    Vec4 at = direction_of({axis, sign}, s, t);
                    for (unsigned c = 0; c < 3; ++c) at[c] *= 3;                                  // its length does not count
                    scene.coordinates(0, at);
                    scene.run();
                    const Vec4 expected = direction_of({axis, sign}, s / 2 + 4 / 64.0f, t / 2 + 4 / 64.0f), seen = scene.seen[0];
                    for (unsigned c = 0; c < 3; ++c) CHECK_NEAR(seen[c] / 3, expected[c], 1e-5);
                }
            }
        }
    }
}

// Readings: a signed byte counts in 2/255, each flag is of its own channel, alpha is like the others.
TEST_CASE(signs) {
    for (const uint32_t value : {0x00u, 0x01u, 0x7Fu, 0x80u, 0x81u, 0xFFu}) {
        const float plain = float(value) / 255, with_sign = float(int8_t(value)) * 2 / 255;
        for (uint32_t flags = 0; flags < 16; ++flags) {
            Scene scene = one_texture();
            set(scene.s, gfx::kTextureFilter, kNearest | flags << 28);
            const uint32_t channels = signed_channels(scene.s, 0);
            CHECK_EQ(channels, (flags >> 1 | (flags & 1) << 3));    // alpha is the lowest flag, then red, green, blue
            CHECK_EQ(uint32_t(texture_view(scene.s, 0).inverted), channels);
            Vec4 texel{};
            for (unsigned c = 0; c < 4; ++c) texel[c] = float(channels >> c & 1 ? value ^ 0x80 : value) / 255;
            scene.texture[0] = [texel](const Vec4&, float) { return texel; };
            show_signed(scene, T0);
            const Fragment f = scene.run();
            CHECK(f.drawn);
            for (unsigned c = 0; c < 4; ++c) CHECK_NEAR(f.color[c] * 2 - 1, std::max(channels >> c & 1 ? with_sign : plain, -1.0f), 2e-5);
            // Compressed texels stay as they are, and get their signs in the shader
            scene.format(0, 0x0C);
            CHECK_EQ(uint32_t(texture_view(scene.s, 0).inverted), 0u);
            scene.texture[0] = solid(value * 0x01010101u);
            const Fragment g = scene.run();
            for (unsigned c = 0; c < 4; ++c) CHECK_NEAR(g.color[c] * 2 - 1, std::max(channels >> c & 1 ? with_sign : plain, -1.0f), 2e-5);
        }
    }
}
TEST_CASE(sixteen_bits) {
    // One number: red and alpha are 1, green its high byte, blue its low one
    Scene scene = one_texture(0x32);
    scene.name = "y16";
    CHECK(texture_view(scene.s, 0).texels == Texels::Y16);
    scene.texture[0] = [](const Vec4&, float) { return Vec4{0x5A7B / 65535.0f, 0, 0, 1}; };
    check_color(scene.run(), {1, 0x5A / 255.0f, 0x7B / 255.0f, 1});
    // Two numbers, E15A in the high half of the word and 7B26 in the low one
    scene.format(0, 0x33);
    scene.name = "yb16ya16";
    CHECK(texture_view(scene.s, 0).texels == Texels::YB16YA16);
    scene.texture[0] = [](const Vec4&, float) { return Vec4{0x7B26 / 65535.0f, 0xE15A / 65535.0f, 0, 1}; };
    check_color(scene.run(), bytes(0xE15A7B26));
}

// Readings: what rounds to 0 in 1/255 dies, and no negative number does.
TEST_CASE(alpha_kill) {
    Scene scene = one_texture();
    scene.name = "alpha_kill";
    set(scene.s, gfx::kTextureControl0, 1u << 30 | 4);
    const auto drawn = [&](float alpha) { scene.texture[0] = [alpha](const Vec4&, float) { return Vec4{1, 1, 1, alpha}; }; return scene.run().drawn; };
    CHECK(!drawn(0));
    CHECK(!drawn(0.4f / 255));
    CHECK(drawn(0.6f / 255));
    CHECK(drawn(1));
    set(scene.s, gfx::kTextureFilter, kNearest | 1u << 28);
    CHECK(!drawn(0x80 / 255.0f));                                   // 00
    CHECK(drawn(0x00 / 255.0f));                                    // 80
    CHECK(drawn(0x01 / 255.0f));                                    // 81
    CHECK(drawn(0x7F / 255.0f));                                    // FF
    // It is the texture that kills, whether something reads the register or not
    set(scene.s, gfx::kTextureFilter, kNearest);
    scene.show(R1);
    CHECK(!drawn(0));
}

TEST_CASE(color_key) {
    Scene scene = one_texture();
    set(scene.s, gfx::kColorKey, 0x80336699);
    scene.texture[0] = solid(0x80336699);
    const auto mode = [&](uint32_t m) { set(scene.s, gfx::kTextureControl0, 1u << 30 | m); scene.name = "color_key_" + std::to_string(m); return scene.run(); };
    check_color(mode(0), bytes(0x80336699));
    check_color(mode(1), bytes(0x00336699));
    check_color(mode(2), {0, 0, 0, 0});
    CHECK(!mode(3).drawn);
    for (const uint32_t other : {0x81336699u, 0x80346699u, 0x80336799u, 0x80336698u}) { scene.texture[0] = solid(other); check_color(mode(3), bytes(other)); }
    // A format without alpha does not compare it, and signs do not change the bytes
    scene.format(0, 7);
    scene.texture[0] = solid(0xFF336699);
    CHECK(!mode(3).drawn);
    scene.format(0, 6);
    set(scene.s, gfx::kTextureFilter, kNearest | 0xFu << 28);
    scene.texture[0] = solid(0x80336699 ^ 0x80808080);
    CHECK(!mode(3).drawn);
    // Another stage's key is another one
    set(scene.s, gfx::kColorKey, 0);
    set(scene.s, gfx::kColorKey + 4, 0x80336699);
    CHECK(mode(3).drawn);
}
// Reading: the key finds the texels, and what the linear filter makes of them does not count.
TEST_CASE(color_key_before_the_filter) {
    Scene scene = one_texture();
    scene.name = "color_key_filter";
    scene.set_stage(0, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 8u | 1u << 16 | 3u << 20 | 3u << 24);
    set(scene.s, gfx::kTextureFilter, kLinear);
    set(scene.s, gfx::kColorKey, 0xFF00FF00);
    scene.texture[0] = grid(8, 8, [](uint32_t x, uint32_t y) { return bytes(x == 4 && y == 4 ? 0xFF00FF00 : 0xFF0000FF); });
    const auto at = [&](uint32_t mode, float x, float y) { set(scene.s, gfx::kTextureControl0, 1u << 30 | mode); scene.coordinates(0, {x / 8, y / 8, 0, 1}); return scene.run(); };
    check_color(at(3, 3.5f, 4.5f), {0, 0, 1, 1});                   // the middle of the neighbour
    CHECK_EQ(scene.reads[0], 4u);
    CHECK(!at(3, 3.75f, 4.5f).drawn);
    CHECK(!at(3, 3.5f + 1 / 128.0f, 4.5f).drawn);
    CHECK(at(3, 3.5f + 1 / 512.0f, 4.5f).drawn);                    // less than 1/256 of it
    check_color(at(2, 3.75f, 4.5f), {0, 0, 0.75f, 0.75f});
    check_color(at(1, 3.75f, 4.5f), {0, 0.25f, 0.75f, 0.75f});
    // Filtered to a colour that the key happens to have
    scene.texture[0] = grid(8, 8, [](uint32_t x, uint32_t) { return Vec4{0, x < 4 ? 1.0f : 0.0f, 0, 1}; });
    set(scene.s, gfx::kColorKey, 0xFF008000);
    check_color(at(3, 4 + 0.5f - 128 / 255.0f, 4.5f), {0, 128 / 255.0f, 0, 1}, 1e-3f);
}

// Readings: nearest, 64 by 64 or so, the number compared is the coordinate's. Function 1 passes where the reference is greater than the texel.
TEST_CASE(depth_comparison) {
    static constexpr bool kPasses[8][3] = {                         // the reference is less than, equal to, greater than the texel
        {false, false, false}, {false, false, true}, {false, true, false}, {false, true, true}, {true, false, false}, {true, false, true}, {true, true, false}, {true, true, true},
    };
    Scene scene;
    scene.stage(2, 2);
    scene.show(T2);
    for (const uint32_t format : {0x2Au, 0x2Cu, 0x2Du}) {
        scene.format(2, format);
        const float maximum = depth_maximum(format), texel = format == 0x2D ? 15.0f : 32767.0f;
        scene.texture[2] = [=](const Vec4&, float) { return Vec4{texel / maximum, 0, 0, 1}; };
        for (uint32_t function = 0; function < 8; ++function) {
            set(scene.s, gfx::kShadowFunction, function);
            scene.name = "shadow_" + std::to_string(function);
            for (int side = -1; side <= 1; ++side) {
                scene.coordinates(2, {0.5f, 0.5f, 2 * (texel + float(side)), 2});
                const float passed = kPasses[function][side + 1] ? 1.0f : 0.0f;
                if (format != 0x2D || side) check_color(scene.run(), {passed, passed, passed, passed});
            }
        }
    }
    // The reference ends at the format's greatest depth and at 0
    scene.format(2, 0x2C);
    set(scene.s, gfx::kShadowFunction, 2);
    scene.texture[2] = [](const Vec4&, float) { return Vec4{1, 0, 0, 1}; };
    scene.coordinates(2, {0, 0, 1e9f, 1});
    check_color(scene.run(), {1, 1, 1, 1});
    scene.texture[2] = [](const Vec4&, float) { return Vec4{0, 0, 0, 1}; };
    scene.coordinates(2, {0, 0, -5, 1});
    check_color(scene.run(), {1, 1, 1, 1});

    // The program for flat textures compares with 0: function 4 shows what is not 0, function 1 nothing
    Scene flat = one_texture(0x2C);
    set(flat.s, gfx::kShadowFunction, 4);
    flat.texture[0] = [](const Vec4& at, float) { return Vec4{at[0] > 0.5f ? 0.25f : 0.0f, 0, 0, 1}; };
    flat.coordinates(0, {0.75f, 0, 9, 1});
    check_color(flat.run(), {1, 1, 1, 1});
    flat.coordinates(0, {0.25f, 0, 9, 1});
    check_color(flat.run(), {0, 0, 0, 0});
    set(flat.s, gfx::kShadowFunction, 1);
    flat.coordinates(0, {0.75f, 0, 9, 1});
    check_color(flat.run(), {0, 0, 0, 0});
}
// With the linear filter the results of four comparisons are mixed, not four depths.
TEST_CASE(shadow_map) {
    Scene scene;
    scene.name = "shadow_map";
    scene.stage(3, 2);
    scene.set_stage(3, gfx::kTextureFormat, 0x2Eu << 8 | 2u << 4 | 8u | 1u << 16);
    scene.set_stage(3, gfx::kTextureImageRect, 16u << 16 | 16);
    scene.set_stage(3, gfx::kTextureFilter, kLinear);
    set(scene.s, gfx::kShadowFunction, 6);                          // light arrives where the reference is not behind the map
    scene.texture[3] = grid(16, 16, [](uint32_t x, uint32_t) { return Vec4{x < 8 ? 0.25f : 0.75f, 0, 0, 1}; });
    scene.inputs[0] = {1, 0.5f, 0.25f, 1};
    scene.combiner(0, words(T3, Diffuse, 0, 0), to(R0, 0, 0), words(Diffuse | Alpha, One, 0, 0), to(R0, 0, 0));
    scene.show(R0);
    const auto light = [&](float x, float depth) { scene.coordinates(3, {2 * x, 2 * 8.5f, 2 * depth * 16777215, 2}); return scene.run().color; };
    CHECK_NEAR(light(4.5f, 0.5f)[0], 0, 1e-5);
    CHECK_NEAR(light(12.5f, 0.5f)[0], 1, 1e-5);
    CHECK_NEAR(light(8, 0.5f)[0], 0.5f, 1e-5);
    CHECK_NEAR(light(7.75f, 0.5f)[1], 0.125f, 1e-5);
    CHECK_NEAR(light(7.75f, 0.1f)[0], 1, 1e-5);
}

// Readings: one white texel in a black texture, seen from places around it.
TEST_CASE(kernels) {
    static constexpr float kPlaces[] = {-1.5f, -1, -0.5f, -0.25f, 0, 0.25f, 0.5f, 1, 1.5f};
    for (const bool gaussian : {false, true}) {
        Scene scene = one_texture();
        scene.name = gaussian ? "gaussian" : "quincunx";
        scene.set_stage(0, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 8u | 1u << 16 | 4u << 20 | 4u << 24);
        set(scene.s, gfx::kTextureFilter, 7u << 16 | 4u << 24 | (gaussian ? 2u : 1u) << 13);
        scene.texture[0] = grid(16, 16, [](uint32_t x, uint32_t y) { return bytes(x == 8 && y == 8 ? 0xFFFFFFFF : 0xFF000000); });
        for (const float dy : kPlaces) {
            for (const float dx : kPlaces) {
                const int x = 8 - int(std::floor(8.5f + dx)), y = 8 - int(std::floor(8.5f + dy));       // where the white texel lies from the one that is read
                const float expected = gaussian ? (std::abs(x) > 1 || std::abs(y) > 1 ? 0 : 0.25f / float((1 + std::abs(x)) * (1 + std::abs(y))))
                                                : x == 0 && y == 0 ? 0.5f : std::abs(x) == 1 && (y == 0 || y == 1) ? 0.125f : 0;
                scene.coordinates(0, {(8.5f + dx) / 16, (8.5f + dy) / 16, 0, 1});
                CHECK_NEAR(scene.run().color[1], expected, 1e-5);
            }
        }
        CHECK_EQ(scene.reads[0], gaussian ? 9u : 5u);
    }
}

TEST_MAIN_BEGIN
    RUN(texels_as_coordinates);
    RUN(borders);
    RUN(borders_of_cubes);
    RUN(signs);
    RUN(sixteen_bits);
    RUN(alpha_kill);
    RUN(color_key);
    RUN(color_key_before_the_filter);
    RUN(depth_comparison);
    RUN(shadow_map);
    RUN(kernels);
TEST_MAIN_END
