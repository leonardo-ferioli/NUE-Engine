// The register combiners: what a console was seen to do with chosen numbers, the set-ups that Direct3D 8 makes for the usual effects, and random words against the
// combiners in plain C++ (fragment_eval.hpp).
#include "fragment_eval.hpp"

using namespace xbox_test;

namespace {

// Spare 0 = op(texture 0 * 1 + texture 1's signed value * 1), in the colours; what is seen is that number.
float sum_with(uint32_t op, float a, float b) {
    Scene scene;
    scene.inputs[0] = {a, a, a, 1};
    scene.inputs[1] = {b, b, b, 1};
    scene.combiner(0, words(Diffuse | Signed, One, Specular | Signed, One), to(0, 0, R0, op), 0, 0);
    scene.show(R0);
    return scene.run().color[0];
}
// A number between -1 and 1 as (x + 1) / 2, after one more stage.
float signed_result(uint32_t color_in, uint32_t color_out, float a, float b) {
    Scene scene;
    scene.inputs[0] = {a, a, a, 1};
    scene.inputs[1] = {b, b, b, 1};
    scene.combiner(0, color_in, color_out, 0, 0);
    scene.combiner(1, words(R0 | Signed, One, One, One), to(0, 0, R0, Halved), 0, 0);
    scene.show(R0);
    return scene.run().color[0] * 2 - 1;
}

}  // namespace

// Readings from a console, in 1/255.
TEST_CASE(scale_and_bias) {
    CHECK_NEAR(sum_with(0, 0.75f, 0.75f), 1.0f, 1e-5);
    CHECK_NEAR(sum_with(Halved, 0.75f, 0.75f), 0.75f, 1e-5);        // the sum has room above 1
    CHECK_NEAR(sum_with(Less, 0.75f, 0.75f), 1.0f, 1e-5);
    CHECK_NEAR(sum_with(Less, 0.625f, 0.625f), 0.75f, 1e-5);
    CHECK_NEAR(sum_with(LessTwice, 0.375f, 0.375f), 0.5f, 1e-5);
    const uint32_t once = words(Diffuse | Signed, One, 0, 0);
    CHECK_NEAR(signed_result(once, to(R0, 0, 0), -0.125f, 0), -0.125f, 1e-5);
    CHECK_NEAR(signed_result(once, to(R0, 0, 0, Twice), -0.125f, 0), -0.25f, 1e-5);
    CHECK_NEAR(signed_result(once, to(R0, 0, 0, FourTimes), -0.125f, 0), -0.5f, 1e-5);
    CHECK_NEAR(signed_result(once, to(R0, 0, 0, Halved), -0.125f, 0), -0.0625f, 1e-5);
    CHECK_NEAR(signed_result(once, to(R0, 0, 0, Less), -0.125f, 0), -0.625f, 1e-5);
    CHECK_NEAR(signed_result(once, to(R0, 0, 0, FourTimes), -0.375f, 0), -1.0f, 1e-5);
}
TEST_CASE(mappings) {
    static constexpr float kOfPositive[8] = {0.7f, 0.3f, 0.4f, -0.4f, 0.2f, -0.2f, 0.7f, -0.7f}, kOfNegative[8] = {0, 1, -1, 1, -0.5f, 0.5f, -0.4f, 0.4f};
    for (uint32_t mapping = 0; mapping < 8; ++mapping) {
        const uint32_t in = words(Diffuse | mapping << 5, One, 0, 0);
        CHECK_NEAR(signed_result(in, to(R0, 0, 0), 0.7f, 0), kOfPositive[mapping], 1e-5);
        CHECK_NEAR(signed_result(in, to(R0, 0, 0), -0.4f, 0), kOfNegative[mapping], 1e-5);
    }
}

// The sum's place takes C * D when the bit is set. The low bit is that of the rounded byte.
TEST_CASE(selection) {
    const auto chosen = [](float alpha, bool high) {
        Scene scene;
        scene.inputs[0] = {1, 0, 0, alpha};
        scene.inputs[1] = {0, 1, 0, 1};
        scene.combiner(0, 0, 0, words(Diffuse | Alpha, One, 0, 0), to(R0, 0, 0));
        scene.combiner(1, words(Diffuse, One, Specular, One), to(0, 0, R1, Mux), 0, 0);
        set(scene.s, gfx::kCombinerControl, 2 | (high ? 1u << 8 : 0));
        scene.show(R1);
        const Fragment f = scene.run();
        CHECK(f.drawn && f.color[0] + f.color[1] == 1);
        return f.color[1] == 1;
    };
    CHECK(!chosen(0x82 / 255.0f, false));
    CHECK(chosen(0x81 / 255.0f, false));
    CHECK(chosen(0x01 / 255.0f, false));
    CHECK(!chosen(0x00 / 255.0f, false));
    CHECK(chosen(0x82 / 255.0f, true));
    CHECK(chosen(0x81 / 255.0f, true));
    CHECK(!chosen(0x7F / 255.0f, true));
    CHECK(!chosen(0x00 / 255.0f, true));
}

// Two results with one place: C * D is what arrives, also when only the other two name it. Colour and alpha follow the same rule.
TEST_CASE(one_register_twice) {
    const uint32_t color = words(C0, One, C1, One), alpha = words(C0 | Alpha, One, C1 | Alpha, One);
    for (const uint32_t places : {to(R0, R0, 0), to(R0, 0, R0), to(0, R0, R0), to(R0, R0, R0)}) {
        Scene scene;
        set(scene.s, gfx::kCombinerConstant0, 0x40FF0000);
        set(scene.s, gfx::kCombinerConstant1, 0x8000FF00);
        scene.combiner(0, color, places, alpha, places);
        scene.show(R0);
        check_color(scene.run(), {0, 1, 0, 128 / 255.0f});
    }
}
TEST_CASE(order_inside_a_stage) {
    // Spare 0 and spare 1 change places: both are read before either is written. The alpha of a register does not move with its colour.
    Scene scene;
    scene.inputs[0] = {0.25f, 0.5f, 0.75f, 0.125f};
    scene.combiner(0, words(Diffuse, One, 0, 0), to(R0, 0, 0), words(Diffuse | Alpha, One, 0, 0), to(R0, 0, 0));
    scene.combiner(1, words(R0, One, R1, One), to(R1, R0, 0), 0, 0);
    scene.show(R1);
    check_color(scene.run(), {0.25f, 0.5f, 0.75f, 0});
    scene.show(R0);
    check_color(scene.run(), {0, 0, 0, 0.125f});
}
TEST_CASE(dot_and_blue) {
    Scene scene;
    scene.inputs[0] = {0.5f, 0.25f, 1, 1};
    scene.inputs[1] = {0.5f, 0.5f, 0.25f, 1};
    scene.combiner(0, words(Diffuse, Specular, Diffuse, One), to(R0, R1, 0, DotAB | BlueAB | BlueCD), 0, 0);
    scene.show(R0);
    check_color(scene.run(), {0.625f, 0.625f, 0.625f, 0.625f});
    scene.show(R1);
    check_color(scene.run(), {0.5f, 0.25f, 1, 1});
    // The part for alpha reads blue where it is not told to read alpha, and what it writes stays when both write
    scene.combiner(0, words(Diffuse, One, 0, 0), to(R0, 0, 0, BlueAB), words(Specular, One, 0, 0), to(R0, 0, 0));
    scene.show(R0);
    check_color(scene.run(), {0.5f, 0.25f, 1, 0.25f});
}

// Specular + spare 0: parts below 0 do not count, inverted or not; the sum goes up to 2. Readings from a console.
TEST_CASE(final_sum) {
    const auto sum = [](float specular, float spare, uint32_t flags, float times) {
        Scene scene;
        scene.inputs[0] = {spare, spare, spare, 1};
        scene.inputs[1] = {specular, specular, specular, 1};
        scene.combiner(0, words(Diffuse | Signed, One, 0, 0), to(R0, 0, 0), 0, 0);
        const uint32_t part = uint32_t(times * 255 + 0.5f);
        set(scene.s, gfx::kFinalConstant0, part << 16 | part << 8 | part);
        set(scene.s, gfx::kFinalCombiner0, words(C0, SumOfTwo, Zero, Zero));
        set(scene.s, gfx::kFinalCombiner1, words(0, 0, One, flags));
        return scene.run().color[0];
    };
    constexpr float half = 128 / 255.0f;
    CHECK_NEAR(sum(0.5f, -0.3f, 0, 1), 0.5f, 1e-4);
    CHECK_NEAR(sum(0.2f, -0.5f, 0, 1), 0.2f, 1e-4);
    CHECK_NEAR(sum(0, -0.3f, 0x20, half), half, 1e-4);
    CHECK_NEAR(sum(1, 1, 0, half), 1, 1e-4);
    CHECK_NEAR(sum(1, 1, 0x80, half), half, 1e-4);
    CHECK_NEAR(sum(0.25f, 0.75f, 0x20, half), 0.5f * half, 1e-4);
    CHECK_NEAR(sum(0.25f, 0.25f, 0x60, half), 1.5f * half, 1e-4);
    CHECK_NEAR(sum(0.25f, 0.25f, 0xE0, half), half, 1e-4);
}
TEST_CASE(final_product_and_blend) {
    Scene scene;
    scene.inputs[0] = {0.5f, 0.25f, 1, 0.25f};
    scene.inputs[1] = {1, 0.5f, 0.5f, 0.75f};
    set(scene.s, gfx::kFinalConstant1, 0x00800000);
    // spare 0 is empty: E * F = diffuse * specular; A = diffuse's alpha blends it with constant 1; D adds specular's alpha, inverted
    set(scene.s, gfx::kFinalCombiner0, words(Diffuse | Alpha, Product, C1, Specular | Alpha | Invert));
    set(scene.s, gfx::kFinalCombiner1, words(Diffuse, Specular, Specular, 0));
    check_color(scene.run(), {0.25f + 0.25f * 0.5f + 0.75f * 128 / 255, 0.25f + 0.25f * 0.125f, 0.25f + 0.25f * 0.5f, 0.5f});
}
TEST_CASE(without_final_words) {
    Scene scene;
    scene.constant_stage(0, {0.5f, 0.5f, 0.5f, 0.375f});
    check_color(scene.run(), {0, 0, 0, 0.375f});                    // spare 0 begins with texture 0's alpha
    Scene none;
    check_color(none.run(), {0, 0, 0, 1});                          // and with 1 where stage 0 has no program
}
TEST_CASE(constants_by_stage) {
    Scene scene;
    for (uint32_t n = 0; n < 8; ++n) {
        set(scene.s, gfx::kCombinerConstant0 + 4 * n, 0x01010101u * (n + 1));
        set(scene.s, gfx::kCombinerConstant1 + 4 * n, 0x01010101u * (0x10 * n + 1));
        scene.combiner(n, words(C0, One, C1, One), to(n == 7 ? R0 : 0, n == 6 ? R1 : 0, 0), 0, 0);
    }
    const auto both = [&](uint32_t flags) { set(scene.s, gfx::kCombinerControl, 8 | flags); scene.show(R0); const float first = scene.run().color[0]; scene.show(R1); return std::array{first * 255, scene.run().color[0] * 255}; };
    CHECK_NEAR(both(0)[0], 1, 1e-3);
    CHECK_NEAR(both(0)[1], 1, 1e-3);
    CHECK_NEAR(both(1u << 12)[0], 8, 1e-3);
    CHECK_NEAR(both(1u << 12)[1], 1, 1e-3);
    CHECK_NEAR(both(1u << 16)[0], 1, 1e-3);
    CHECK_NEAR(both(1u << 16)[1], 0x61, 1e-3);
}

// ---- as Direct3D sets them up
TEST_CASE(texture_times_diffuse) {
    Scene scene;
    scene.name = "modulate";
    scene.stage(0, 1);
    scene.coordinates(0, {0.5f, 0.25f, 0, 1});
    scene.texture[0] = solid(0x80FF8040);
    scene.inputs[0] = {0.5f, 1, 0.75f, 0.5f};
    scene.combiner(0, words(Diffuse, T0, 0, 0), to(R0, 0, 0), words(Diffuse | Alpha, T0 | Alpha, 0, 0), to(R0, 0, 0));
    scene.show(R0);
    check_color(scene.run(), {0.5f, 128 / 255.0f, 0.75f * 64 / 255, 64 / 255.0f});
    CHECK_NEAR(scene.seen[0][0], 0.5f, 1e-6);
    CHECK_NEAR(scene.seen[0][1], 0.25f, 1e-6);
}
TEST_CASE(add_and_blend) {
    Scene scene;
    scene.name = "add_and_blend";
    scene.stage(0, 1);
    scene.stage(1, 1);
    scene.texture[0] = solid(0x40804020);
    scene.texture[1] = solid(0xFF202020);
    scene.combiner(0, words(T0, One, T1, One), to(0, 0, R0), 0, 0);
    scene.show(R0);
    check_color(scene.run(), {160 / 255.0f, 96 / 255.0f, 64 / 255.0f, 64 / 255.0f});
    // By texture 0's alpha: A * B + (1 - A) * D
    scene.combiner(0, words(T0 | Alpha, T0, T0 | Alpha | Invert, T1), to(0, 0, R0), 0, 0);
    constexpr float a = 64 / 255.0f;
    check_color(scene.run(), {(a * 128 + (1 - a) * 32) / 255, (a * 64 + (1 - a) * 32) / 255, 32 / 255.0f, a});
}
TEST_CASE(bump_by_dot_product) {
    // A normal in a texture and a light in the diffuse colour, both packed into 0 to 1
    Scene scene;
    scene.name = "dot3";
    scene.stage(0, 1);
    scene.stage(1, 1);
    scene.texture[0] = solid(0xFF80FF80);                           // about (0, 1, 0)
    scene.texture[1] = solid(0xFF4080FF);
    scene.inputs[0] = {0.5f, 0.75f, 0.5f, 1};                       // (0, 0.5, 0)
    scene.combiner(0, words(T0 | Expand, Diffuse | Expand, 0, 0), to(R0, 0, 0, DotAB), 0, 0);
    scene.combiner(1, words(R0, T1, 0, 0), to(R0, 0, 0), 0, 0);
    scene.show(R0);
    check_color(scene.run(), {0.5f * 64 / 255, 0.5f * 128 / 255, 0.5f, 1});
}

TEST_CASE(random_words) {
    Random random(20011115);
    uint32_t compared = 0, kept = 0;
    for (uint32_t round = 0; round < 1500; ++round) {
        RandomCombiners made(random, 1 + round % 8);
        if (round % 50 == 0) made.scene.name = "combiners_" + std::to_string(kept++);
        const CombinerTrace expected = CombinerChip(made.scene.s, made.in).run();
        const Fragment f = made.scene.run();
        if (expected.close_call) continue;
        ++compared;
        for (unsigned c = 0; c < 4; ++c) {
            CHECK_NEAR(f.color[c], expected.color[c], 1e-3);
            if (std::fabs(f.color[c] - expected.color[c]) > 1e-3) { std::printf("  round %u, component %u\n", round, c); return; }
        }
    }
    CHECK(compared > 1000);
}

TEST_MAIN_BEGIN
    RUN(scale_and_bias);
    RUN(mappings);
    RUN(selection);
    RUN(one_register_twice);
    RUN(order_inside_a_stage);
    RUN(dot_and_blue);
    RUN(final_sum);
    RUN(final_product_and_blend);
    RUN(without_final_words);
    RUN(constants_by_stage);
    RUN(texture_times_diffuse);
    RUN(add_and_blend);
    RUN(bump_by_dot_product);
    RUN(random_words);
TEST_MAIN_END
