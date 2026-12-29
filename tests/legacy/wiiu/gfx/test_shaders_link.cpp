// A vertex and a pixel program that belong together only by the semantics in the registers; and what trim() leaves of a key.
#include "test_shaders_kit.hpp"

#include <algorithm>

using namespace shaders_kit;

namespace {
struct Pair { ShaderKey vertex, pixel; };

// The vertex program: a position from three floats, a colour from four bytes, a place in a texture from two halves, scaled by a uniform block. The pixel program: texture * colour.
Pair textured_triangle() {
    Pair k;
    Program v;
    v.flow(CALL_FS);
    v.alu({reduction(op2::DOT4, 4, 1, {r(1, 0), r(1, 1), r(1, 2), one()}, {kc0(0, 0), kc0(0, 1), kc0(0, 2), kc0(0, 3)}),
           reduction(op2::DOT4, 4, 2, {r(1, 0), r(1, 1), r(1, 2), one()}, {kc0(1, 0), kc0(1, 1), kc0(1, 2), kc0(1, 3)}),
           {op3i(op3::MULADD, x(3), r(3, 0), kc0(2, 0), kc0(2, 2)), op3i(op3::MULADD, y(3), r(3, 1), kc0(2, 1), kc0(2, 3)), mov(z(4), r(1, 2)), mov(w(4), one())}},
          ALU, {1, 0, 1});
    v.export_position(4).exports(EXPORT, 2, 0, 3).export_parameter(1, 2);              // parameter 0 the place, 1 the colour
    k.vertex = vertex_key(v);
    const std::vector<latte::AttribStream> streams = {
        {0, 0, 0, 0x11, 0, 0, 0x00010205, 3}, {1, 0, 12, 0x0A, 0, 0, 0x00010203, 3}, {2, 1, 0, 0x08, 0, 0, 0x00010405, 3}, {6, 1, 4, 0x13, 0, 0, 0x00010203, 3}};
    CHECK(latte::read_fetch_shader(latte::make_fetch_shader(streams), k.vertex.fetch, nullptr));
    k.vertex.semantics[0] = 0; k.vertex.semantics[1] = 1; k.vertex.semantics[2] = 2;   // R1, R2, R3
    k.vertex.outputs.fill(0xFFFFFFFF);
    k.vertex.outputs[0] = 0xFFFF0A03;                                                  // parameter 0 has semantic 3, parameter 1 has 10

    Program p;
    Tex t;
    t.op = 16; t.target = 2; t.source = 1; t.select = {0, 1, 2, 3};
    p.tex({t}).alu({{op(op2::MUL, x(0), r(0, 0), r(2, 0)), op(op2::MUL, y(0), r(0, 1), r(2, 1)), op(op2::MUL, z(0), r(0, 2), r(2, 2)), op(op2::MUL, w(0), r(0, 3), r(2, 3))}}).export_pixel(0, 0);
    k.pixel.stage = d3d11x::Stage::Pixel;
    k.pixel.code = p.words();
    k.pixel.input_control[0] = 2;
    k.pixel.semantics[0] = 10;                                                         // the colour first: the other way round than it was written
    k.pixel.semantics[1] = 3;
    k.pixel.outputs = k.vertex.outputs;
    k.pixel.output_control = 0xF;
    return k;
}

void draw(const Pair& k) {
    Machine v(k.vertex), p(k.pixel);
    if (!v.ready || !p.ready) return;
    std::vector<uint8_t> first, second;
    for (const float f : {2.0f, 3.0f, 0.5f}) put_be(first, bits(f));
    first.insert(first.end(), {255, 51, 0, 255});
    second.insert(second.end(), {0x38, 0x00, 0x34, 0x00});                             // halves: 0.5, 0.25
    second.resize(20);
    feed(v.program, v.call, {{0, first}, {1, second}});
    for (const float f : {2.0f, 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.5f, 0.5f, 2.0f, 0.125f, 0.25f}) v.blocks[1].push_back(bits(f));
    v.run();
    CHECK_NEAR(v.call.position[0], 5, 0);
    CHECK_NEAR(v.call.position[1], -2.5, 0);
    CHECK_NEAR(v.call.position[2], 0.5, 0);
    CHECK_NEAR(v.call.position[3], 1, 0);
    // What the rasteriser does with a triangle of one colour: the outputs of one program are the inputs of the other, by location.
    p.call.inputs = v.call.outputs;
    spirv::SampleRequest asked;
    p.call.sample = [&](const spirv::SampleRequest& r) { asked = r; return Vec4{0.5f, 0.5f, 0.5f, 1}; };
    p.run();
    CHECK_NEAR(asked.at[0], 0.5 * 0.5 + 0.125, 0);
    CHECK_NEAR(asked.at[1], 0.25 * 2 + 0.25, 0);
    CHECK_NEAR(p.number(0, 0), 0.5, 0);
    CHECK_NEAR(p.number(0, 1), 0.1, 1e-7);
    CHECK_NEAR(p.number(0, 2), 0, 0);
    CHECK_NEAR(p.number(0, 3), 1, 0);
}
}  // namespace

TEST_CASE(a_textured_triangle) { draw(textured_triangle()); }

TEST_CASE(a_trimmed_key_draws_the_same) {
    Pair k = textured_triangle();
    const Pair before = k;
    k.vertex.alpha_test = 0x123; k.vertex.color_control = 7; k.vertex.targets.fill(2); k.vertex.interpolation = 99; k.vertex.registers = 40; k.vertex.uniform_registers = true;
    k.vertex.textures.fill(latte::kTexture3D);
    k.pixel.fetch = k.vertex.fetch; k.pixel.clip_control = 0xFFFFFFFF; k.pixel.textures[4] = latte::kTextureCube; k.pixel.registers = 12; k.pixel.semantics[5] = 88; k.pixel.targets[3] = 1;
    k.pixel.export_control = 0xFFF; k.pixel.interpolation = 0x7FFD;
    latte::trim(k.vertex);
    latte::trim(k.pixel);
    draw(k);
    // Whatever else was in the registers, the key is the same.
    Pair other = before;
    latte::trim(other.vertex);
    latte::trim(other.pixel);
    CHECK(k.vertex == other.vertex);
    CHECK(k.pixel == other.pixel);
    CHECK_EQ(k.vertex.fetch.size(), size_t(3));                                        // the fourth has no register
    CHECK_EQ(k.pixel.outputs[0], 0xFFFF0A03u);
    // Twice is as good as once.
    latte::trim(other.pixel);
    CHECK(k.pixel == other.pixel);
}

TEST_CASE(what_matters_stays) {
    Pair k = textured_triangle();
    ShaderKey a = k.pixel, b = k.pixel;
    a.textures[0] = latte::kTexture2DArray;
    latte::trim(a); latte::trim(b);
    CHECK(!(a == b));
    a = k.pixel; a.alpha_test = 12; b = k.pixel;
    latte::trim(a); latte::trim(b);
    CHECK(!(a == b));
    a = k.pixel; a.semantics[1] |= 1u << 12;                                           // without perspective
    latte::trim(a);
    CHECK(!(a == b));
    a = k.vertex; a.fetch[0].offset = 16; b = k.vertex;
    latte::trim(a); latte::trim(b);
    CHECK(!(a == b));
    a = k.vertex; a.clip_control = 0;
    latte::trim(a);
    CHECK(!(a == b));
    a = k.vertex; a.primitive = 1;
    latte::trim(a);
    CHECK(!(a == b));
}

TEST_CASE(all_parameters) {
    // Thirty-two vectors, written backwards and read in order.
    Program v, p;
    for (uint32_t n = 0; n < 32; n += 4) {
        Group g;
        for (uint32_t k = 0; k < 4; ++k) g.push_back(mov(d(1 + n, k), lit(float(n + k))));
        v.alu({g});
    }
    v.export_position(1);
    for (uint32_t n = 0; n < 32; ++n) v.export_parameter(31 - n, 1 + n / 4 * 4);
    ShaderKey vk = vertex_key(v);
    for (uint32_t n = 0; n < 32; ++n) vk.outputs[n / 4] |= (100 + n) << (n % 4 * 8);
    Machine vertex(vk);
    vertex.run();
    CHECK_EQ(vertex.call.outputs.size(), size_t(32));
    p.exports(EXPORT_DONE, 0, 0, 24, 8);
    ShaderKey pk = pixel_key(p, 32);
    pk.outputs = vk.outputs;
    for (uint32_t n = 0; n < 32; ++n) pk.semantics[n] = (100 + (n * 7 + 3) % 32) | 1u << 10;
    Machine pixel(pk);
    pixel.call.inputs = vertex.call.outputs;
    pixel.run();
    for (uint32_t n = 0; n < 8; ++n) {
        const uint32_t parameter = ((24 + n) * 7 + 3) % 32, from = (31 - parameter) / 4 * 4;
        for (uint32_t k = 0; k < 4; ++k) CHECK_NEAR(pixel.number(n, k), from + k, 0);
    }
}

TEST_MAIN_BEGIN
    RUN(a_textured_triangle);
    RUN(a_trimmed_key_draws_the_same);
    RUN(what_matters_stays);
    RUN(all_parameters);
TEST_MAIN_END
