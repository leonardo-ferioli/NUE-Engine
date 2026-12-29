// The programs of the texture stages: what each of them reads, where, and what kills a fragment. Numbers called readings are from a console (docs/THIRD_PARTY_XBOX.md).
#include "fragment_eval.hpp"

using namespace xbox_test;

namespace {

constexpr uint32_t kBytes[8] = {0x00, 0x01, 0x40, 0x7F, 0x80, 0x81, 0xC0, 0xFF};

// The column of a texture 256 texels wide that a coordinate reads, with the edges repeated.
int column(float coordinate) { return int(std::clamp(std::floor(coordinate * 256 + 1e-3f), 0.0f, 255.0f)); }

void check_at(const Vec4& at, float x, float y, float z = 0, float within = 1e-5f) {
    CHECK_NEAR(at[0], x, within);
    CHECK_NEAR(at[1], y, within);
    CHECK_NEAR(at[2], z, within);
}

// Stage 0 has the vectors' source; stages 1 to 3 make dot products of it.
Scene dots(uint32_t texel, uint32_t mapping, uint32_t second, uint32_t third = 0) {
    Scene scene;
    scene.stage(0, 1);
    scene.texture[0] = solid(texel);
    scene.stage(1, 0x11);
    scene.stage(2, second);
    if (third) scene.stage(3, third);
    set(scene.s, gfx::kDotMapping, mapping * 0x111);
    return scene;
}

// The depth that a fragment is given, in the units of a 24-bit buffer.
double units(Scene& scene) { const Fragment f = scene.run(); CHECK(f.drawn); return double(f.depth) * 16777215.0; }

}  // namespace

TEST_CASE(coordinates) {
    Scene scene;
    scene.name = "projective";
    scene.stage(0, 1);
    scene.stage(1, 2);
    scene.set_stage(1, gfx::kTextureFormat, 6u << 8 | 3u << 4 | 8u | 1u << 16 | 4u << 20 | 4u << 24 | 4u << 28);                // a volume
    scene.stage(2, 3);
    scene.set_stage(2, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 4u | 8u | 1u << 16 | 4u << 20 | 4u << 24);                      // a cube
    scene.coordinates(0, {1, 0.5f, 9, 4});
    scene.coordinates(1, {1, 0.5f, 3, 4});
    scene.coordinates(2, {1, 0.5f, -3, 4});
    scene.texture[0] = solid(0xFF102030);
    scene.show(T0);
    check_color(scene.run(), {16 / 255.0f, 32 / 255.0f, 48 / 255.0f, 1});
    check_at(scene.seen[0], 0.25f, 0.125f);
    check_at(scene.seen[1], 0.25f, 0.125f, 0.75f);
    check_at(scene.seen[2], 1, 0.5f, -3);                           // a direction is not divided
}

// A texture of another kind than the program's. Facts of xemu, and readings for a cube map read as a plane.
TEST_CASE(other_shapes) {
    constexpr uint32_t cube = 6u << 8 | 2u << 4 | 4u | 8u | 1u << 16 | 4u << 20 | 4u << 24, volume = 6u << 8 | 3u << 4 | 8u | 1u << 16 | 4u << 20 | 4u << 24 | 4u << 28;
    Scene scene;
    scene.stage(0, 1);
    scene.set_stage(0, gfx::kTextureFormat, cube);
    scene.coordinates(0, {0.5f, 0.25f, 0, 1});
    scene.run();
    check_at(scene.seen[0], 1, 0.25f, -0.5f, 1e-3f);
    scene.coordinates(0, {1.5f, 0.25f, 0, 1});                      // around the face
    scene.run();
    check_at(scene.seen[0], 1, 0.25f, 0.5f, 1e-3f);

    scene.set_stage(0, gfx::kTextureFormat, volume);
    scene.coordinates(0, {0.5f, 0.25f, 0.75f, 1});
    scene.run();
    check_at(scene.seen[0], 0.5f, 0.25f, 0);

    Scene direction;
    direction.stage(0, 3);
    const struct { Vec4 at; float u, v; } faces[] = {
        {{2, 1, 0.5f, 1}, -0.25f, 0.5f}, {{-2, 1, 0.5f, 1}, 0.25f, 0.5f}, {{1, 2, 0.5f, 1}, 0.5f, -0.25f}, {{1, -2, 0.5f, 1}, 0.5f, 0.25f},
        {{1, 0.5f, 2, 1}, 0.5f, 0.25f}, {{1, 0.5f, -2, 1}, -0.5f, 0.25f}, {{0, 0, 0, 1}, 0, 0},
    };
    for (const auto& face : faces) {
        direction.coordinates(0, face.at);
        direction.run();
        CHECK_NEAR(direction.seen[0][0], face.u, 1e-5);
        CHECK_NEAR(direction.seen[0][1], face.v, 1e-5);
    }
}
TEST_CASE(direction_without_length) {
    Scene scene;
    scene.stage(3, 3);
    scene.set_stage(3, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 4u | 8u | 1u << 16 | 6u << 20 | 6u << 24);
    for (const float zero : {0.0f, -0.0f}) {
        scene.coordinates(3, {zero, zero, zero, 1});
        scene.run();
        const Vec4& d = scene.seen[3];                              // the first texel of the face +x: s = -z, t = -y, both at their beginning
        CHECK(d[0] > std::fabs(d[1]) && d[0] > std::fabs(d[2]));
        CHECK((1 - d[2] / d[0]) / 2 * 64 < 1 && (1 - d[1] / d[0]) / 2 * 64 < 1);
    }
}

TEST_CASE(off_and_pass_through) {
    Scene scene;
    scene.name = "pass_through";
    scene.constant_stage(1, {0.25f, 1.5f, -0.5f, 0.75f});
    scene.show(T1);
    check_color(scene.run(), {0.25f, 1, 0, 0.75f});
    // A stage that is off has one colour, also with a program that needs no texture; and a clip plane there kills nothing
    set(scene.s, gfx::kTextureControl0 + 0x40, 0);
    check_color(scene.run(), {0, 0, 0, 1});
    set(scene.s, gfx::kStagePrograms, 5u << 5);
    scene.coordinates(1, {-1, -1, -1, -1});
    check_color(scene.run(), {0, 0, 0, 1});
    // A program where it cannot stand, and a number that is none
    for (const uint32_t program : {6u, 9u, 0x11u, 0x13u, 0x1Fu}) {
        Scene first;
        first.stage(0, program);
        first.show(T0);
        check_color(first.run(), {0, 0, 0, 1});
        CHECK_EQ(first.reads[0], 0u);
    }
}
TEST_CASE(clip_planes) {
    Scene scene;
    scene.name = "clip_planes";
    scene.stage(2, 5);
    scene.show(T2);
    for (uint32_t modes = 0; modes < 16; ++modes) {
        set(scene.s, gfx::kClipPlaneMode, modes << 8);
        for (uint32_t signs = 0; signs < 16; ++signs) {
            const auto part = [&](unsigned n) { return signs >> n & 1 ? -0.25f : n & 1 ? 0.5f : 0.0f; };
            scene.coordinates(2, {part(0), part(1), part(2), part(3)});
            const Fragment f = scene.run();
            CHECK_EQ(f.drawn, modes == signs);                      // mode 0 kills what is negative, mode 1 what is not
            if (f.drawn) check_color(f, {0, 0, 0, 0});
        }
    }
}

// Readings: 256 texels, the middle one read without a shift, and a quarter of the source's blue or green.
TEST_CASE(bump) {
    static constexpr int kReadings[8] = {128, 129, 160, 192, 64, 65, 96, 128};
    Scene scene;
    scene.name = "bump";
    scene.stage(0, 1);
    scene.stage(1, 6);
    scene.coordinates(1, {128.5f / 256, 0.25f, 0, 2});              // nothing is divided by q
    const auto matrix = [&](float a, float b, float c, float d) { const float m[4] = {a, b, c, d}; for (uint32_t n = 0; n < 4; ++n) setf(scene.s, gfx::kTextureBumpMatrix + 0x40 + 4 * n, m[n]); };
    for (unsigned n = 0; n < 8; ++n) {
        const float shift = float(int8_t(kBytes[n])) / 512;
        for (const uint32_t signs : {0u, 0xFu}) {                   // the shifts are signed whatever the state says
            // With signs the texture is delivered with its highest bits inverted
            const uint32_t invert = signs ? 0x80 : 0;
            set(scene.s, gfx::kTextureFilter, 0x01010000u | signs << 28);
            scene.texture[0] = solid((0xFF00FF00u | kBytes[n]) ^ (signs ? 0x80808080u : 0));
            matrix(0.25f, 0, 0, 0);
            scene.run();
            CHECK_EQ(column(scene.seen[1][0]), kReadings[n]);
            check_at(scene.seen[1], 128.5f / 256 + shift, 0.25f);
            matrix(0, 0.25f, 0, 0);
            scene.run();
            check_at(scene.seen[1], 128.5f / 256, 0.25f + shift);
            scene.texture[0] = solid((kBytes[n] ^ invert) << 8 | 0x5A0000 | invert);
            matrix(0, 0, 0.25f, 0);
            scene.run();
            check_at(scene.seen[1], 128.5f / 256, 0.25f + shift);
            matrix(0, 0, 0, 0.25f);
            scene.run();
            check_at(scene.seen[1], 128.5f / 256 + shift, 0.25f);
        }
    }
}
TEST_CASE(bump_with_luminance) {
    static constexpr int kPlain[8] = {0, 1, 64, 127, 128, 129, 192, 255}, kScaled[8] = {127, 128, 159, 191, 191, 192, 223, 255};
    Scene scene;
    scene.name = "bump_luminance";
    scene.stage(0, 1);
    scene.stage(3, 7);
    set(scene.s, gfx::kStageInputs, 0);
    scene.texture[3] = solid(0xE1FFFFFF);
    scene.show(T3);
    for (unsigned n = 0; n < 8; ++n) {
        scene.texture[0] = solid(kBytes[n] << 16);
        setf(scene.s, gfx::kTextureBumpScale + 0xC0, 1);
        setf(scene.s, gfx::kTextureBumpOffset + 0xC0, 0);
        const Fragment plain = scene.run();
        CHECK_NEAR(plain.color[1] * 255, kPlain[n], 0.51);
        CHECK_NEAR(plain.color[3] * 255, 0xE1, 0.01);               // alpha keeps what it is
        setf(scene.s, gfx::kTextureBumpScale + 0xC0, 0.5f);
        setf(scene.s, gfx::kTextureBumpOffset + 0xC0, 0.5f);
        CHECK_NEAR(scene.run().color[2] * 255, kScaled[n], 0.51);
    }
}

// Readings: s is the product with red and t the one with minus red, each as the column of a texture 256 wide.
TEST_CASE(dot_mappings) {
    static constexpr int kRed[4][8] = {{0, 1, 64, 127, 128, 129, 192, 255}, {0, 0, 0, 0, 0, 2, 129, 255}, {1, 3, 129, 255, 0, 0, 0, 0}, {0, 2, 129, 255, 0, 0, 0, 0}};
    static constexpr int kMinusRed[4][8] = {{0, 0, 0, 0, 0, 0, 0, 0}, {255, 255, 129, 2, 0, 0, 0, 0}, {0, 0, 0, 0, 255, 253, 127, 1}, {0, 0, 0, 0, 255, 255, 129, 2}};
    for (uint32_t mapping = 0; mapping < 4; ++mapping) {
        for (unsigned n = 0; n < 8; ++n) {
            Scene scene = dots(kBytes[n] << 16, mapping, 9);
            if (n == 0) scene.name = "dot_st_" + std::to_string(mapping);
            scene.coordinates(1, {1, 0, 0, 1});
            scene.coordinates(2, {-1, 0, 0, 1});
            scene.run();
            CHECK_EQ(column(scene.seen[2][0]), kRed[mapping][n]);
            CHECK_EQ(column(scene.seen[2][1]), kMinusRed[mapping][n]);
            const Vec4 before = scene.seen[2];
            // The same bytes from a texture whose channels are signed
            set(scene.s, gfx::kTextureFilter, 0xF1010000u);
            scene.texture[0] = solid(kBytes[n] << 16 ^ 0x80808080u);
            scene.run();
            check_at(scene.seen[2], before[0], before[1]);
        }
    }
    // Green and blue have the other two coordinates; each stage its own mapping
    Scene scene = dots(0xFF2040A0, 0, 9);
    set(scene.s, gfx::kDotMapping, 0x010);                          // stage 1: 0, stage 2: 1
    scene.coordinates(1, {0, 2, 4, 1});
    scene.coordinates(2, {0, 0, 1, 1});
    scene.run();
    check_at(scene.seen[2], (2 * 64 + 4 * 160) / 255.0f, 32 / 127.0f);
}

// Two numbers of 16 bits in a texel. Readings: the depths of a quotient by them, as a 24-bit buffer holds them.
TEST_CASE(words_in_a_texel) {
    Scene scene = dots(0x12345678, 4, 0xA);
    scene.name = "dot_zw";
    scene.coordinates(1, {65535, 0, 0, 1});
    scene.coordinates(2, {0, 0, 1, 1});
    CHECK_NEAR(units(scene), 0x1234, 1.01);
    scene.coordinates(1, {0, 65535, 0, 1});
    CHECK_NEAR(units(scene), 0x5678, 1.01);
    scene.coordinates(1, {0, 0, 4660, 1});
    CHECK_NEAR(units(scene), 0x1234, 1.01);
    scene.coordinates(1, {65535, 0, 0, 1});
    scene.coordinates(2, {0, 256, 0, 1});
    CHECK_NEAR(units(scene), 0x35, 1.01);
    scene.texture[0] = solid(0xFF345678);                           // alpha counts as the format's
    CHECK_NEAR(units(scene), 0x2F3, 1.01);

    // On the half sphere: 1234 and 5678 over 7FFF, and the height over them
    Scene half = dots(0x12345678, 7, 0xA);
    half.coordinates(2, {0, 0, 1, 1});
    half.coordinates(1, {65535, 0, 0, 1});
    CHECK_NEAR(units(half), 0x003252, 2.01);
    half.coordinates(1, {0, 65535, 0, 1});
    CHECK_NEAR(units(half), 0x00EF0C, 4.01);
    half.coordinates(1, {-65535, 0, 0, 1});
    CHECK_NEAR(units(half), 0xFFFFFF, 0.01);                        // negative: as far as the buffer goes
    half.texture[0] = solid(0xEDCCA988);                            // both negative
    CHECK_NEAR(units(half), 0x003252, 2.01);
    half.coordinates(1, {65535, 0, 0, 1});
    CHECK_NEAR(units(half), 0xFFFFFF, 0.01);

    // Mappings 5 and 6 with numbers whose results follow from their definition
    Scene d3d = dots(0x80008000, 5, 9);
    d3d.coordinates(1, {1, 0, 0, 1});
    d3d.coordinates(2, {0, 0, 1, 1});
    d3d.run();
    check_at(d3d.seen[2], 0, 1);
    d3d.texture[0] = solid(0xFFFF8000);
    d3d.run();
    check_at(d3d.seen[2], 1, 0, 0, 1e-3f);                          // a root near 0
    Scene gl = dots(0x7FFF0000, 6, 9);
    gl.coordinates(1, {1, 0, 0, 1});
    gl.coordinates(2, {0, 1, 0, 1});
    gl.run();
    check_at(gl.seen[2], 1, 0.5f / 32767.5f);
}

// Readings of quotients in a buffer of whole numbers, and of the ends.
TEST_CASE(depth_from_two_products) {
    Scene scene = dots(0xFFFFFFFF, 0, 0xA);
    scene.show(T2);
    const auto quotient = [&](float over, float under) { scene.coordinates(1, {over, 0, 0, 1}); scene.coordinates(2, {under, 0, 0, 1}); return units(scene); };
    const struct { float over, under; double depth; } readings[] = {{0, 1, 0}, {0.25f, 1, 0}, {0.5f, 1, 0}, {1, 4, 0}, {1, 1, 1}, {1.5f, 1, 1}, {255, 1, 255}, {256, 1, 256}, {65536, 1, 65536},
        {16777215, 1, 16777215}, {33554432, 1, 16777215}, {-1, 1, 16777215}, {1, -1, 16777215}};
    for (const auto& reading : readings) CHECK_NEAR(quotient(reading.over, reading.under), reading.depth, 0.01 + reading.depth * 1e-7);
    check_color(scene.run(), {0, 0, 0, 0});
    // A buffer of floats keeps the fraction
    set(scene.s, gfx::kControl0, 1u << 12);
    CHECK_NEAR(quotient(1.5f, 1), 1.5, 1e-5);
}

TEST_CASE(reflections) {
    constexpr uint32_t cube = 6u << 8 | 2u << 4 | 4u | 8u | 1u << 16 | 6u << 20 | 6u << 24;
    const auto scene_of = [&](uint32_t program, Vec4 normal, Vec4 eye) {
        Scene scene = dots(0xFFFFFFFF, 0, 0x11, program);
        scene.set_stage(3, gfx::kTextureFormat, cube);
        for (uint32_t n = 0; n < 3; ++n) {
            scene.coordinates(1 + n, {normal[n], 0, 0, program == 0x12 ? 1.0f : eye[n]});
            setf(scene.s, gfx::kEyeVector + 4 * n, program == 0x12 ? eye[n] : 7.0f);
        }
        return scene;
    };
    for (const uint32_t program : {0x0Cu, 0x12u}) {                 // the eye from the fourth coordinates, and the constant one
        Scene scene = scene_of(program, {1, 1, 0}, {0, 1, 0});
        scene.name = "reflection_" + std::to_string(program);
        scene.run();
        check_at(scene.seen[3], 1, 0, 0);
        scene = scene_of(program, {0, 0, 2}, {0.5f, 0.25f, 1});     // the normal's length does not count, the eye's does
        scene.run();
        check_at(scene.seen[3], -0.5f, -0.25f, 1);
        scene = scene_of(program, {0, 0, 0}, {0, 0, 1});            // reading: the first texel of +x, whatever the eye is
        scene.run();
        CHECK(scene.seen[3][0] == 1 && scene.seen[3][1] > 0.99f && scene.seen[3][2] > 0.99f);
    }
    Scene straight = scene_of(0x0E, {0.5f, -0.25f, 2}, {});
    straight.name = "dot_str_cube";
    straight.run();
    check_at(straight.seen[3], 0.5f, -0.25f, 2);
    Scene volume = scene_of(0x0D, {0.5f, -0.25f, 2}, {});
    volume.name = "dot_str_3d";
    volume.set_stage(3, gfx::kTextureFormat, 6u << 8 | 3u << 4 | 8u | 1u << 16 | 4u << 20 | 4u << 24 | 4u << 28);
    volume.run();
    check_at(volume.seen[3], 0.5f, -0.25f, 2);
}
// The third row is of the stage after it: its coordinates, its mapping and its source, while that stage does something else.
TEST_CASE(diffuse_reflection) {
    Scene scene = dots(0xFF408020, 0, 0x0B, 1);
    scene.name = "reflect_diffuse";
    scene.set_stage(2, gfx::kTextureFormat, 6u << 8 | 2u << 4 | 4u | 8u | 1u << 16 | 6u << 20 | 6u << 24);
    set(scene.s, gfx::kDotMapping, 0x100);
    scene.coordinates(1, {1, 0, 0, 1});
    scene.coordinates(2, {0, 1, 0, 1});
    scene.coordinates(3, {0, 0, 0.5f, 1});
    scene.run();
    check_at(scene.seen[2], 64 / 255.0f, 128 / 255.0f, (32 - 128) / 127.0f * 0.5f);
    check_at(scene.seen[3], 0, 0, 0);
}

TEST_CASE(dependent_reads) {
    Scene scene;
    scene.name = "dependent";
    scene.stage(0, 1);
    scene.stage(1, 1);
    scene.stage(2, 0xF);
    scene.stage(3, 0x10);
    set(scene.s, gfx::kStageInputs, 1u << 16 | 2u << 20);           // stage 2 reads stage 1, stage 3 reads stage 2
    scene.texture[0] = solid(0x11223344);
    scene.texture[1] = solid(0x80402010);
    scene.texture[2] = solid(0x01FF9933);
    scene.run();
    check_at(scene.seen[2], 0x80 / 255.0f, 0x40 / 255.0f);
    check_at(scene.seen[3], 0x99 / 255.0f, 0x33 / 255.0f);
    // A stage cannot read itself or a later one
    set(scene.s, gfx::kStageInputs, 2u << 16 | 3u << 20);
    scene.run();
    check_at(scene.seen[2], 0x11 / 255.0f, 0x22 / 255.0f);
    check_at(scene.seen[3], 0x33 / 255.0f, 0x44 / 255.0f);
}
// By its description only: nobody has published a reading of it.
TEST_CASE(brdf) {
    Scene scene;
    scene.name = "brdf";
    for (uint32_t n = 0; n < 2; ++n) {
        scene.stage(n, 1);
        scene.format(n, 0x33);
    }
    scene.stage(2, 8);
    scene.set_stage(2, gfx::kTextureFormat, 6u << 8 | 3u << 4 | 8u | 1u << 16 | 4u << 20 | 4u << 24 | 4u << 28);
    const auto angles = [](uint32_t theta, uint32_t phi) { return [=](const Vec4&, float) { return Vec4{phi / 65535.0f, theta / 65535.0f, 0, 1}; }; };
    scene.texture[0] = angles(0x4000, 0x9000);
    scene.texture[1] = angles(0xC000, 0x1000);
    scene.run();
    check_at(scene.seen[2], 0x4000 / 65535.0f, 0xC000 / 65535.0f, 0x8000 / 65535.0f);
}

// Any programs, textures of any kind in any format and any filter: a shader that runs, and that spirv-val finds valid.
TEST_CASE(random_states) {
    static constexpr std::array<uint32_t, 16> kFormats{0x00, 0x05, 0x06, 0x07, 0x0C, 0x0F, 0x12, 0x1E, 0x28, 0x2A, 0x2D, 0x2E, 0x31, 0x32, 0x33, 0x3A};
    Random random(1888);
    for (uint32_t round = 0; round < 600; ++round) {
        RandomCombiners made(random, random.below(9));
        Scene& scene = made.scene;
        if (round % 5 == 0) scene.name = "random_" + std::to_string(round / 5);
        gfx::KelvinState& s = scene.s;
        set(s, gfx::kStagePrograms, random.word());
        for (uint32_t n = 0; n < 4; ++n) {
            const uint32_t kind = random.below(3), sizes = random.word() & 0x33300000;
            scene.set_stage(n, gfx::kTextureFormat, random.of(kFormats) << 8 | (kind == 1 ? 3u : 2u) << 4 | (kind == 2 ? 4u : 0u) | (random.below(4) ? 8u : 0u) | 1u << 16 | sizes);
            scene.set_stage(n, gfx::kTextureImageRect, 0x00400020);
            scene.set_stage(n, gfx::kTextureControl0, (random.below(8) ? 1u << 30 : 0) | (random.below(3) ? 0 : random.below(8)));
            scene.set_stage(n, gfx::kTextureFilter, (random.below(3) ? 0 : random.below(16)) << 28 | (1 + random.below(4)) << 24 | (1 + random.below(7)) << 16 | random.below(4) << 13);
            scene.texture[n] = [&random](const Vec4&, float) { return random.color(); };
            scene.coordinates(n, random.color());
            for (uint32_t i = 0; i < 6; ++i) setf(s, gfx::kTextureBumpMatrix + 0x40 * n + 4 * i, random.number(-1, 1));
        }
        for (const uint32_t method : {gfx::kDotMapping, gfx::kStageInputs, gfx::kClipPlaneMode, gfx::kShadowFunction, gfx::kAlphaFunction, gfx::kAlphaReference}) set(s, method, random.word());
        set(s, gfx::kControl0, random.below(4) ? 0 : random.word() & 0x11000);
        set(s, gfx::kAlphaTestEnable, random.below(2));
        set(s, gfx::kTwoSidedLighting, random.below(2));
        set(s, gfx::kShadeMode, random.below(4) ? 0x1D01 : 0x1D00);
        set(s, gfx::kFogEnable, random.below(2));
        set(s, gfx::kFogMode, 0x800 + random.below(5));
        const Fragment f = scene.run();
        if (!f.drawn) continue;
        for (const float c : f.color) CHECK(c >= 0 && c <= 1);
        CHECK(f.depth >= 0 && f.depth <= 1);
    }
}

TEST_MAIN_BEGIN
    RUN(coordinates);
    RUN(other_shapes);
    RUN(direction_without_length);
    RUN(off_and_pass_through);
    RUN(clip_planes);
    RUN(bump);
    RUN(bump_with_luminance);
    RUN(dot_mappings);
    RUN(words_in_a_texel);
    RUN(depth_from_two_products);
    RUN(reflections);
    RUN(diffuse_reflection);
    RUN(dependent_reads);
    RUN(brdf);
    RUN(random_states);
TEST_MAIN_END
