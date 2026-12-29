// What a pixel program begins with and what it ends with: parameters, position, side; colours by target and kind of number, the alpha test, depth.
#include "test_shaders_kit.hpp"

#include <cmath>
#include <limits>

using namespace shaders_kit;

TEST_CASE(colours_and_targets) {
    // Four exports; the mask opens targets 0, 2, 3 and 7. The n-th export goes to the n-th open target.
    Program p;
    p.exports(EXPORT, 0, 0, 0, 3).exports(EXPORT_DONE, 0, 3, 3);
    ShaderKey k = pixel_key(p, 4);
    k.output_control = 0xF000350F;
    k.targets = {0, 1, 1, 0, 0, 0, 0, 2};
    Machine m(k);
    for (uint32_t n = 0; n < 4; ++n) m.call.inputs[n] = floats(float(n * 4 + 1), float(n * 4 + 2), float(n * 4 + 3), float(n * 4 + 4));
    m.run();
    CHECK_EQ(m.program.shader.color_outputs, 0b10001101u);
    CHECK_EQ(m.call.outputs.size(), size_t(4));
    for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), n + 1, 0);
    CHECK_EQ(m.word(2, 0), bits(5));                                                   // mask 5: x and z; the others are 0, 0, 0, 1
    CHECK_EQ(m.word(2, 1), 0u);
    CHECK_EQ(m.word(2, 2), bits(7));
    CHECK_EQ(m.word(2, 3), 1u);
    CHECK_NEAR(m.number(3, 0), 9, 0);
    CHECK_NEAR(m.number(3, 1), 10, 0);
    CHECK_NEAR(m.number(3, 2), 0, 0);
    CHECK_NEAR(m.number(3, 3), 1, 0);
    CHECK_EQ(m.word(7, 3), bits(16));
}

TEST_CASE(one_colour_for_all_targets) {
    Program p;
    p.export_pixel(0, 0, {2, 4, 5, 7});                                                // z, 0, 1 and nothing: that component stays 0
    ShaderKey k = pixel_key(p);
    k.output_control = 0xF0F;
    k.color_control = 2;                                                               // MULTIWRITE_ENABLE
    Machine m(k);
    m.call.inputs[0] = floats(1, 2, 3, 4);
    m.run();
    CHECK_EQ(m.program.shader.color_outputs, 0b101u);
    for (const uint32_t target : {0u, 2u}) {
        CHECK_EQ(m.word(target, 0), bits(3));
        CHECK_EQ(m.word(target, 1), 0u);
        CHECK_EQ(m.word(target, 2), bits(1));
        CHECK_EQ(m.word(target, 3), 0u);
    }
}

TEST_CASE(a_colour_in_two_exports) {
    Program p;
    p.exports(EXPORT, 0, 0, 0, 1, {0, 1, 7, 7}).export_pixel(0, 0, {7, 7, 1, 0});
    Machine m(pixel_key(p));
    m.call.inputs[0] = floats(1, 2, 3, 4);
    m.run();
    static constexpr float kExpected[4] = {1, 2, 2, 1};
    for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), kExpected[n], 0);
}

TEST_CASE(the_alpha_test) {
    Program p;
    p.export_pixel(0, 0);
    for (uint32_t how = 0; how < 8; ++how) {
        for (const uint32_t more : {8u, 0u, 8u | 1u << 8}) {                           // on, off, on but passed over
            ShaderKey k = pixel_key(p);
            k.alpha_test = how | more;
            Machine m(k);
            m.layer.alpha_reference = 0.5f;
            for (const float alpha : {0.25f, 0.5f, 0.75f, std::numeric_limits<float>::quiet_NaN()}) {
                m.call.inputs[0] = floats(0, 0, 0, alpha);
                m.run();
                const bool passes[8] = {false, alpha < 0.5f, alpha == 0.5f, alpha <= 0.5f, alpha > 0.5f, alpha != 0.5f, alpha >= 0.5f, true};
                CHECK_EQ(m.call.discarded, more == 8 && !passes[how]);
            }
        }
    }
}

TEST_CASE(depth_and_samples) {
    Program p;
    p.exports(EXPORT, 0, 0, 0).export_pixel(61, 1);
    for (const uint32_t control : {0u, 1u, 0x101u}) {
        ShaderKey k = pixel_key(p, 2);
        k.export_control = control;
        Machine m(k);
        m.call.inputs[1] = {bits(0.375f), 0, 0b0101, 0};
        m.run();
        CHECK_EQ(m.program.shader.writes_depth, control != 0);
        CHECK_NEAR(m.call.depth, control ? 0.375 : -1, 0);
        CHECK_EQ(m.call.builtin_outputs.count(spirv::BiSampleMask), size_t(control >> 8));
        if (control >> 8) CHECK_EQ(m.call.builtin_outputs[spirv::BiSampleMask][0], 5u);
    }
    ShaderKey k = pixel_key(p, 2);
    k.export_control = 2;
    refused(k, "stencil");
}

TEST_CASE(parameters_that_no_vertex_program_writes) {
    // DEFAULT_VAL: 0, 0, 0, 0; 0, 0, 0, 1; 1, 1, 1, 0; 1, 1, 1, 1.
    Program p;
    p.exports(EXPORT_DONE, 0, 0, 0, 4);
    ShaderKey k = pixel_key(p, 4);
    k.outputs.fill(0xFFFFFFFF);
    for (uint32_t n = 0; n < 4; ++n) k.semantics[n] = 77 | n << 8;
    Machine m(k);
    m.run();
    static constexpr float kExpected[4][4] = {{0, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1, 0}, {1, 1, 1, 1}};
    for (uint32_t n = 0; n < 4; ++n) for (uint32_t i = 0; i < 4; ++i) CHECK_NEAR(m.number(n, i), kExpected[n][i], 0);
}

TEST_CASE(position_and_side) {
    Program p;
    p.exports(EXPORT_DONE, 0, 0, 0, 4);
    ShaderKey k = pixel_key(p, 2);
    k.input_control[0] |= 1u << 8 | 1u << 10;                                          // the position in R1, in place of its parameter
    k.input_control[1] = 1u << 8 | 2u << 9 | 3u << 12;                                 // the side in R3.z
    k.registers = 4;
    for (const bool whole : {false, true}) {
        k.input_control[1] = (k.input_control[1] & ~(1u << 11)) | uint32_t(whole) << 11;
        Machine m(k);
        m.layer.pixel_scale[0] = 0.5f; m.layer.pixel_scale[1] = 0.25f;
        m.call.inputs[0] = floats(9, 8, 7, 6);
        m.call.builtins[spirv::BiFragCoord] = floats(101, 42, 0.75f, 0.125f);          // w: 1 / w
        for (const bool front : {true, false}) {
            m.call.builtins[spirv::BiFrontFacing] = {front, 0, 0, 0};
            m.run();
            CHECK_NEAR(m.number(0, 0), 9, 0);
            CHECK_NEAR(m.number(1, 0), 50.5, 0);
            CHECK_NEAR(m.number(1, 1), 10.5, 0);
            CHECK_NEAR(m.number(1, 2), 0.75, 0);
            CHECK_NEAR(m.number(1, 3), 8, 0);
            CHECK_EQ(m.word(3, 2), whole ? uint32_t(front) : front ? bits(1) : bits(-1));
            CHECK_EQ(m.word(3, 0), 0u);
        }
    }
}

TEST_CASE(points) {
    // SPI_INTERP_CONTROL_0: in a point, a parameter that says so has its place in it instead: s, t, 0, 1.
    Program p;
    p.exports(EXPORT_DONE, 0, 0, 0, 2);
    ShaderKey k = pixel_key(p, 2);
    k.semantics[1] |= 1u << 17;
    k.interpolation = 1 | 1u << 1 | 2u << 2 | 3u << 5 | 0u << 8 | 1u << 11;
    for (const bool upside : {false, true}) for (const uint32_t primitive : {1u, 4u}) {
        k.primitive = primitive;
        k.interpolation = (k.interpolation & ~(1u << 14)) | uint32_t(upside) << 14;
        Machine m(k);
        m.call.inputs[0] = floats(1, 2, 3, 4);
        m.call.inputs[1] = floats(5, 6, 7, 8);
        m.call.builtins[spirv::BiPointCoord] = floats(0.25f, 0.125f);
        m.run();
        CHECK_NEAR(m.number(0, 0), 1, 0);
        CHECK_NEAR(m.number(1, 0), primitive == 1 ? 0.25 : 5, 0);
        CHECK_NEAR(m.number(1, 1), primitive == 1 ? upside ? 0.875 : 0.125 : 6, 0);
        CHECK_NEAR(m.number(1, 2), primitive == 1 ? 0 : 7, 0);
        CHECK_NEAR(m.number(1, 3), primitive == 1 ? 1 : 8, 0);
    }
}

TEST_CASE(not_translated) {
    Program p;
    p.exports(EXPORT_DONE, 0, 0, 0, 2);
    ShaderKey k = pixel_key(p, 2);
    k.input_control[1] = 1;
    refused(k, "GEN_INDEX_PIX");
    k = pixel_key(p, 2);
    k.semantics[1] = k.semantics[0] ^ 1u << 12;                                        // the same parameter, once with perspective and once without
    k.semantics[0] &= ~(1u << 10); k.semantics[1] &= ~(1u << 10);
    refused(k, "two ways");
    refused(pixel_key(Program().export_position(0)), "pixel program exports a vertex");
    refused(pixel_key(Program().export_pixel(8, 0)), "does not exist");
}

TEST_MAIN_BEGIN
    RUN(colours_and_targets);
    RUN(one_colour_for_all_targets);
    RUN(a_colour_in_two_exports);
    RUN(the_alpha_test);
    RUN(depth_and_samples);
    RUN(parameters_that_no_vertex_program_writes);
    RUN(position_and_side);
    RUN(points);
    RUN(not_translated);
TEST_MAIN_END
