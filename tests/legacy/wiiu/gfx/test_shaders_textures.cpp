// Texture instructions: what is asked of the texture, for each of the eight kinds, each way to say the level, offsets, comparisons, whole numbers; and what the program gets back.
#include "test_shaders_kit.hpp"

#include "shaders/microcode/isa.hpp"

#include <algorithm>
#include <cmath>

using namespace shaders_kit;
namespace tex = latte::microcode::tex;

static Tex texture(uint32_t op, uint32_t target, uint32_t source = 0) {
    Tex t;
    t.op = op; t.resource = 2; t.sampler = 3; t.target = target; t.source = source;
    return t;
}
static ShaderKey key_with(const Program& p, uint32_t dimension, uint32_t inputs = 1) {
    ShaderKey k = pixel_key(p, inputs);
    k.textures[2] = uint8_t(dimension);
    return k;
}

// A machine that keeps what the last instruction asked for.
struct Textured : Machine {
    spirv::SampleRequest asked;
    uint32_t requests = 0;
    explicit Textured(const ShaderKey& key) : Machine(key) { listen(call); call.images[image()] = {64, 32, 8, 6, 5, 4}; }
    uint32_t image() const { return binding(d3d11x::BindingKind::Texture, 2); }
    void listen(spirv::Invocation& i) {
        i.sample = [this](const spirv::SampleRequest& r) { asked = r; ++requests; return Vec4{0.25f, 0.5f, 0.75f, 1}; };
        i.sample_integers = [this](const spirv::SampleRequest& r) { asked = r; ++requests; return Bits4{1, 0x80000000, 0xFFFFFFFF, 4}; };
    }
};

struct Kind { uint32_t key, dimension; bool arrayed; uint32_t coordinates; };
static constexpr Kind kSampled[] = {
    {latte::kTexture1D, 0, false, 1}, {latte::kTexture2D, 1, false, 2}, {latte::kTexture3D, 2, false, 3}, {latte::kTexture1DArray, 0, true, 2}, {latte::kTexture2DArray, 1, true, 3},
};

TEST_CASE(every_dimension) {
    for (const Kind& k : kSampled) {
        Program p;
        p.tex({texture(tex::SAMPLE, 1)}).export_pixel(0, 1);
        Textured m(key_with(p, k.key));
        m.call.inputs[0] = floats(0.125f, 0.25f, 3, 9);
        m.run();
        CHECK_EQ(m.requests, 1u);
        CHECK_EQ(m.asked.texture, m.image());
        CHECK_EQ(m.asked.sampler, m.binding(d3d11x::BindingKind::Sampler, 3));
        CHECK_EQ(m.asked.dimension, k.dimension);
        CHECK_EQ(m.asked.arrayed, k.arrayed);
        CHECK(!m.asked.has_lod && !m.asked.fetch && !m.asked.compare);
        const float in[3] = {0.125f, 0.25f, 3};
        for (uint32_t n = 0; n < k.coordinates; ++n) CHECK_NEAR(m.asked.at[n], in[n], 0);
        for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), 0.25 * (n + 1), 0);
    }
}

TEST_CASE(a_cube) {
    // The whole way: CUBE, the division, SAMPLE. What the texture sees has the direction that the program began with.
    Program p;
    p.alu({cube(1, 0), {op(op2::RECIP_IEEE, none(0), absolute(r(1, 2)))},
           {op3i(op3::MULADD, x(2), r(1, 1), ps(), lit(1.5f)), op3i(op3::MULADD, y(2), r(1, 0), ps(), lit(1.5f)), mov(z(2), r(1, 3))}});
    p.tex({texture(tex::SAMPLE, 3, 2)}).export_pixel(0, 3);
    Textured m(key_with(p, latte::kTextureCube));
    static constexpr float kDirections[][3] = {{2, 0.5f, -1}, {-3, 1, 2}, {0.25f, 4, 1}, {1, -2, 0.5f}, {0.5f, -0.25f, 8}, {1, 0.75f, -1.5f}, {1, 0, 0}, {0, 0, -1}};
    for (const auto& d : kDirections) {
        m.call.inputs[0] = floats(d[0], d[1], d[2]);
        m.run();
        CHECK_EQ(m.asked.dimension, 3u);
        const float major = std::max({std::fabs(d[0]), std::fabs(d[1]), std::fabs(d[2])});
        for (uint32_t n = 0; n < 3; ++n) CHECK_NEAR(m.asked.at[n], d[n] / major, 1e-6);
    }
}

TEST_CASE(ways_to_say_the_level) {
    const auto ask = [](Tex t, uint32_t kind = latte::kTexture2D) {
        Program p;
        t.target = 1;
        p.tex({texture(tex::SET_GRADIENTS_H, 0, 1), texture(tex::SET_GRADIENTS_V, 0, 2), t}).export_pixel(0, 1);
        Textured m(key_with(p, kind, 3));
        m.call.inputs[0] = floats(0.5f, 0.25f, 1, 2.5f);
        m.call.inputs[1] = floats(0.125f, 0, 0.5f);
        m.call.inputs[2] = floats(0, 0.25f, 0.75f);
        m.run();
        return m.asked;
    };
    spirv::SampleRequest a = ask(texture(tex::SAMPLE + 1, 0));
    CHECK(a.has_lod);
    CHECK_NEAR(a.lod, 2.5, 0);
    a = ask(texture(tex::SAMPLE + 2, 0));
    CHECK(!a.has_lod);
    CHECK_NEAR(a.bias, 2.5, 0);
    a = ask(texture(tex::SAMPLE + 3, 0));
    CHECK(a.has_lod);
    CHECK_NEAR(a.lod, 0, 0);
    a = ask(texture(tex::SAMPLE + 4, 0));
    CHECK(a.has_gradient && !a.has_lod);
    CHECK_NEAR(a.dx[0], 0.125, 0);
    CHECK_NEAR(a.dy[1], 0.25, 0);
    a = ask(texture(tex::SAMPLE + 4, 0), latte::kTexture3D);
    CHECK_NEAR(a.dx[2], 0.5, 0);
    CHECK_NEAR(a.dy[2], 0.75, 0);
    a = ask(texture(tex::SAMPLE + 5, 0));                                              // L, LB and LZ with gradients of their own: a level that is given wins
    CHECK_NEAR(a.lod, 2.5, 0);
    a = ask(texture(tex::SAMPLE + 7, 0));
    CHECK(a.has_lod && !a.has_gradient);
    a = ask(texture(tex::SAMPLE + 6, 0));                                              // the bias as a larger step: two to the 2.5th
    CHECK(a.has_gradient && !a.has_lod);
    CHECK_NEAR(a.dx[0], 0.125 * 5.65685425, 1e-6);
    // The bias of the instruction, in sixteenths: with each of them.
    Tex t = texture(tex::SAMPLE, 0);
    t.bias = -24;
    CHECK_NEAR(ask(t).bias, -1.5, 0);
    t.op = tex::SAMPLE + 1;
    CHECK_NEAR(ask(t).lod, 1, 0);
    t.op = tex::SAMPLE + 4;
    t.bias = 16;
    CHECK_NEAR(ask(t).dx[0], 0.25, 1e-7);
    // A vertex program has no neighbours: level 0.
    Program p;
    p.tex({texture(tex::SAMPLE, 1)}).export_position(1);
    ShaderKey k = vertex_key(p);
    k.textures[2] = latte::kTexture2D;
    Textured m(k);
    m.call.builtins[spirv::BiVertexIndex] = {0, 0, 0, 0};
    m.call.builtins[spirv::BiInstanceIndex] = {0, 0, 0, 0};
    m.run();
    CHECK(m.asked.has_lod);
    CHECK_NEAR(m.asked.lod, 0, 0);
    CHECK_NEAR(m.call.position[1], 0.5, 0);
}

TEST_CASE(offsets_and_texel_coordinates) {
    const auto ask = [](std::array<int32_t, 3> offset, uint32_t normalized) {
        Program p;
        Tex t = texture(tex::SAMPLE, 1);
        t.offset = offset; t.normalized = normalized;
        p.tex({t}).export_pixel(0, 1);
        Textured m(key_with(p, latte::kTexture2D));
        m.call.inputs[0] = floats(0.5f, 16);
        m.run();
        return m.asked;
    };
    spirv::SampleRequest a = ask({4, -6, 0}, 15);
    CHECK_EQ(a.offset[0], 2);
    CHECK_EQ(a.offset[1], -3);
    CHECK_NEAR(a.at[0], 0.5, 0);
    a = ask({3, -2, 0}, 15);                                                           // half a texel: all of it goes into the coordinates
    CHECK_EQ(a.offset[0], 0);
    CHECK_EQ(a.offset[1], 0);
    CHECK_NEAR(a.at[0], 0.5 + 1.5 / 64, 1e-7);
    CHECK_NEAR(a.at[1], 16 - 1.0 / 32, 1e-5);
    a = ask({0, 0, 0}, 13);                                                            // y counts in texels
    CHECK_NEAR(a.at[0], 0.5, 0);
    CHECK_NEAR(a.at[1], 0.5, 0);
    a = ask({0, 1, 0}, 13);
    CHECK_NEAR(a.at[1], 16.5 / 32, 1e-7);
}

TEST_CASE(comparisons) {
    const auto run = [](uint32_t op, uint32_t kind, bool also_plain = false) {
        Program p;
        std::vector<Tex> list{texture(op, 1)};
        if (also_plain) list.push_back(texture(tex::SAMPLE, 2));
        p.tex(list).export_pixel(0, 1).export_pixel(1, 2);
        Textured m(key_with(p, kind));
        m.call.inputs[0] = floats(0.5f, 0.25f, 0.75f, 3);
        m.run();
        for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), 0.25, 0);
        if (also_plain) {
            // One sampler used in two ways: it has two places.
            CHECK_EQ(m.program.samplers.size(), size_t(2));
            CHECK(m.program.samplers[0] == (latte::SamplerUse{3, 3, false}));
            CHECK(m.program.samplers[1] == (latte::SamplerUse{3, 0, true}));
        }
        return m.asked;
    };
    spirv::SampleRequest a = run(tex::SAMPLE + 8, latte::kTexture2D);
    CHECK(a.compare && !a.has_lod);
    CHECK_NEAR(a.reference, 3, 0);
    a = run(tex::SAMPLE + 9, latte::kTexture2D);                                       // the level has the place of the reference, which moves to z
    CHECK(a.compare && a.has_lod);
    CHECK_NEAR(a.reference, 0.75, 0);
    CHECK_NEAR(a.lod, 3, 0);
    a = run(tex::SAMPLE + 10, latte::kTexture2D);
    CHECK(a.compare && !a.has_lod);
    CHECK_NEAR(a.reference, 0.75, 0);
    CHECK_NEAR(a.bias, 3, 0);
    a = run(tex::SAMPLE + 12, latte::kTexture2D);
    CHECK(a.compare && a.has_gradient);
    CHECK_NEAR(a.reference, 3, 0);
    a = run(tex::SAMPLE + 11, latte::kTexture2DArray);
    CHECK(a.compare && a.has_lod);
    CHECK_NEAR(a.reference, 3, 0);
    CHECK_NEAR(a.at[2], 0.75, 0);
    run(tex::SAMPLE + 8, latte::kTexture2D, true);
}

TEST_CASE(four_texels) {
    Program p;
    p.tex({texture(tex::FETCH4, 1)}).export_pixel(0, 1);
    Textured m(key_with(p, latte::kTexture2D));
    m.call.inputs[0] = floats(0.5f, 0.25f);
    m.run();
    CHECK(m.asked.gather);
    CHECK_EQ(m.asked.component, 0u);
    // The evaluator gives (0,1), (1,1), (1,0), (0,0); the console wants (1,0), (0,1), (1,1), (0,0).
    static constexpr float kExpected[4] = {0.75f, 0.25f, 0.5f, 1};
    for (uint32_t n = 0; n < 4; ++n) CHECK_NEAR(m.number(0, n), kExpected[n], 0);
    Textured layers(key_with(p, latte::kTexture2DArray));
    layers.call.inputs[0] = floats(0.5f, 0.25f, 4);
    layers.run();
    CHECK(layers.asked.gather && layers.asked.arrayed);
    CHECK_NEAR(layers.asked.at[2], 4, 0);
    Textured cube_map(key_with(p, latte::kTextureCube));
    cube_map.call.inputs[0] = floats(1.75f, 1.5f, 5);                                  // the face of -z, half way to its edge
    cube_map.run();
    CHECK(cube_map.asked.gather);
    CHECK_NEAR(cube_map.asked.at[0], -0.5, 0);
    CHECK_NEAR(cube_map.asked.at[1], 0, 0);
    CHECK_NEAR(cube_map.asked.at[2], -1, 0);
    refused(key_with(p, latte::kTexture3D), "FETCH4");
}

TEST_CASE(one_texel) {
    static constexpr Kind kKinds[] = {{latte::kTexture1D, 0, false, 1}, {latte::kTexture2D, 1, false, 2}, {latte::kTexture3D, 2, false, 3}, {latte::kTexture1DArray, 0, true, 2},
                                      {latte::kTexture2DArray, 1, true, 3}, {latte::kTextureMsaa, 1, false, 2}, {latte::kTextureMsaaArray, 1, true, 3}};
    for (const Kind& k : kKinds) {
        Program p;
        Tex t = texture(tex::LD, 1);
        t.offset = {2, 0, 0};
        p.tex({t}).export_pixel(0, 1);
        Textured m(key_with(p, k.key));
        m.call.inputs[0] = {10, 20, 3, 2};
        m.run();
        CHECK(m.asked.fetch);
        CHECK_EQ(m.asked.dimension, k.dimension);
        CHECK_EQ(m.asked.arrayed, k.arrayed);
        static constexpr float kAt[3] = {11, 20, 3};
        for (uint32_t n = 0; n < k.coordinates; ++n) CHECK_NEAR(m.asked.at[n], kAt[n], 0);
        const bool samples = k.key == latte::kTextureMsaa || k.key == latte::kTextureMsaaArray;
        CHECK_EQ(m.asked.sample, samples ? 2u : 0u);
        CHECK_NEAR(m.asked.lod, samples ? 0 : 2, 0);
        CHECK_NEAR(m.number(0, 1), 0.5, 0);
    }
}

TEST_CASE(textures_of_integers) {
    for (const uint32_t number : {uint32_t(latte::kTextureUint), uint32_t(latte::kTextureSint)}) {
        for (const uint32_t op : {uint32_t(tex::SAMPLE + 3), uint32_t(tex::LD), uint32_t(tex::FETCH4)}) {
            Program p;
            p.tex({texture(op, 1)}).export_pixel(0, 1);
            Textured m(key_with(p, latte::kTexture2D | number));
            m.run();
            const bool four = op == tex::FETCH4;
            CHECK_EQ(m.word(0, 0), four ? 0xFFFFFFFFu : 1u);
            CHECK_EQ(m.word(0, 1), four ? 1u : 0x80000000u);
            CHECK_EQ(m.word(0, 3), 4u);
        }
    }
}

TEST_CASE(results_and_coordinates_are_chosen) {
    Program p;
    Tex t = texture(tex::SAMPLE, 1);
    t.from = {3, 4, 5, 0}; t.select = {2, 7, 5, 4};                                    // coordinates w, 0; results z, nothing, 1, 0
    p.alu({{mov(y(1), lit(42.0f)), mov(w(1), lit(42.0f))}}).tex({t}).export_pixel(0, 1);
    Textured m(key_with(p, latte::kTexture3D));
    m.call.inputs[0] = floats(1, 2, 3, 0.5f);
    m.run();
    CHECK_NEAR(m.asked.at[0], 0.5, 0);
    CHECK_NEAR(m.asked.at[1], 0, 0);
    CHECK_NEAR(m.asked.at[2], 1, 0);
    CHECK_NEAR(m.number(0, 0), 0.75, 0);
    CHECK_NEAR(m.number(0, 1), 42, 0);
    CHECK_NEAR(m.number(0, 2), 1, 0);
    CHECK_NEAR(m.number(0, 3), 0, 0);
}

TEST_CASE(sizes) {
    static constexpr struct { uint32_t kind; uint32_t size[4]; } kCases[] = {
        {latte::kTexture1D, {32, 0, 0, 5}},      {latte::kTexture2D, {32, 16, 0, 5}},      {latte::kTexture3D, {32, 16, 4, 5}},   {latte::kTextureCube, {32, 16, 0, 5}},
        {latte::kTexture1DArray, {32, 6, 0, 5}}, {latte::kTexture2DArray, {32, 16, 6, 5}}, {latte::kTextureMsaa, {64, 32, 0, 4}}, {latte::kTextureMsaaArray, {64, 32, 6, 4}},
    };
    for (const auto& k : kCases) {
        Program p;
        p.tex({texture(tex::GET_TEXTURE_RESINFO, 1), texture(tex::GET_NUMBER_OF_SAMPLES, 2)}).export_pixel(0, 1).export_pixel(1, 2);
        Textured m(key_with(p, k.kind));
        m.call.inputs[0] = {1, 1, 1, 1};                                               // of level 1
        m.run();
        for (uint32_t n = 0; n < 4; ++n) CHECK_EQ(m.word(0, n), k.size[n]);
        CHECK_EQ(m.word(1, 3), k.kind == latte::kTextureMsaa || k.kind == latte::kTextureMsaaArray ? 4u : 1u);
        CHECK_EQ(m.requests, 0u);
    }
}

TEST_CASE(neighbours) {
    // Differences between pixels, the level that they give, and gradients that are kept for a later instruction.
    Program p;
    p.tex({texture(tex::GET_GRADIENTS_H, 1), texture(tex::GET_GRADIENTS_V, 2), texture(tex::GET_COMP_TEX_LOD, 3), texture(tex::KEEP_GRADIENTS, 0), texture(tex::SAMPLE + 4, 4)});
    p.export_pixel(0, 1).export_pixel(1, 2).export_pixel(2, 3);
    Textured m(key_with(p, latte::kTexture2D));
    std::array<spirv::Invocation, 4> quad;
    for (uint32_t n = 0; n < 4; ++n) {
        quad[n].inputs[0] = floats(0.5f + (n & 1) * 0.0625f, 0.25f + float(n >> 1) * 0.03125f);      // 4 texels of 64, 1 of 32
        quad[n].images[m.image()] = {64, 32, 1, 1, 5, 1};
        m.listen(quad[n]);
    }
    if (!m.run_quad(quad)) return;
    for (const spirv::Invocation& i : quad) {
        CHECK_NEAR(number(i.outputs.at(0)[0]), 0.0625, 0);
        CHECK_NEAR(number(i.outputs.at(0)[1]), 0, 0);
        CHECK_NEAR(number(i.outputs.at(1)[1]), 0.03125, 0);
        CHECK_NEAR(number(i.outputs.at(2)[0]), 2, 1e-6);
        CHECK_NEAR(number(i.outputs.at(2)[1]), 2, 1e-6);
    }
    CHECK(m.asked.has_gradient);
    CHECK_NEAR(m.asked.dx[0], 0.0625, 0);
    CHECK_NEAR(m.asked.dy[1], 0.03125, 0);
}

TEST_CASE(only_some_pixels_sample) {
    Program p;
    p.alu({{mov(x(1), lit(-1.0f)), op(op2::PRED_SETGT, none(1), r(0, 0), zero()).execute()}}, PUSH_BEFORE);
    p.tex({texture(tex::SAMPLE + 3, 1)}).flow(POP, 0, 1).export_pixel(0, 1);
    Textured m(key_with(p, latte::kTexture2D));
    for (const float v : {1.0f, -1.0f}) {
        m.requests = 0;
        m.call.inputs[0] = floats(v);
        m.run();
        CHECK_EQ(m.requests, v > 0 ? 1u : 0u);
        CHECK_NEAR(m.number(0, 0), v > 0 ? 0.25 : -1, 0);
    }
}

TEST_CASE(not_translated) {
    const auto stops = [](const Tex& t, uint32_t kind, const char* reason) { refused(key_with(Program().tex({t}).export_pixel(0, 1), kind), reason); };
    stops(texture(tex::GET_LERP, 1), latte::kTexture2D, "GET_LERP");
    stops(texture(tex::PASS, 1), latte::kTexture2D, "PASS");
    stops(texture(tex::SET_CUBEMAP_INDEX, 1), latte::kTexture2D, "SET_CUBEMAP_INDEX");
    stops(texture(tex::LD, 1), latte::kTextureCube, "LD of a cube");
    stops(texture(tex::SAMPLE, 1), latte::kTextureMsaa, "several samples");
    stops(texture(tex::SAMPLE + 8, 1), latte::kTexture2D | latte::kTextureUint, "integers");
    stops(texture(tex::SAMPLE + 9, 1), latte::kTexture2DArray, "reference");
    Tex t = texture(tex::SAMPLE, 1);
    t.resource = 16;
    stops(t, latte::kTexture2D, "texture unit 16");
    t.resource = 2; t.sampler = 16;
    stops(t, latte::kTexture2D, "sampler 16");
}

TEST_MAIN_BEGIN
    RUN(every_dimension);
    RUN(a_cube);
    RUN(ways_to_say_the_level);
    RUN(offsets_and_texel_coordinates);
    RUN(comparisons);
    RUN(four_texels);
    RUN(one_texel);
    RUN(textures_of_integers);
    RUN(results_and_coordinates_are_chosen);
    RUN(sizes);
    RUN(neighbours);
    RUN(only_some_pixels_sample);
    RUN(not_translated);
TEST_MAIN_END
