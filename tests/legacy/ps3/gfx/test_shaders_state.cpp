// The registers of the RSX that become keys and uniforms, and one triangle's way from its registers to a colour.
#include "test_shaders_kit.hpp"

#include <memory>

using namespace shaders_kit;
using namespace rsx_asm;

namespace {
void set(State& s, uint32_t method, uint32_t value) { s.registers[method / 4] = value; }
void set(State& s, uint32_t method, float value) { set(s, method, bits(value)); }
}  // namespace

TEST_CASE(vertex_key) {
    const auto state = std::make_unique<State>();
    VertexCode p;
    p.vec(vp::MOV, O(vp::HPOS), v(0));
    p.vec(vp::ADD, O(vp::TEX0), v(8), c(3)).end();
    const auto words = p.words(20);
    std::copy(words.begin(), words.end(), state->vertex_program.begin() + 20);
    set(*state, 0x1EA0, 20u);
    set(*state, 0x1FF4, 1u << 14);
    set(*state, 0x1740, 0x0C32u);                                              // three floats, 12 bytes apart
    set(*state, 0x1740 + 4 * 4, 0x0844u);                                      // an array that the program does not read
    set(*state, 0x1740 + 8 * 4, 0x0002u);                                      // no array
    VertexKey key;
    key.formats[0] = 0x32;                                                     // the caller's
    read_key(*state, key);
    CHECK(key.program == words && key.start == 20 && key.first == 20 && key.output_mask == 1u << 14);
    CHECK_EQ(key.inputs, 1u);
    CHECK_EQ(uint32_t(key.formats[0]), 0x32u);
    set(*state, 0x1EA0, 100u);                                                 // nothing is there
    read_key(*state, key);
    CHECK(key.program.empty() && !translate_vertex(key).error.empty());
}

TEST_CASE(fragment_key) {
    const auto state = std::make_unique<State>();
    State& s = *state;
    FragmentKey key;
    set(s, 0x220, 1u);
    CHECK(read_key(s, false, key));
    FragmentKey plain;
    CHECK(key == plain);

    set(s, 0x1D60, 0x0200044Eu);                                               // with the number of registers, which is no matter of the code
    set(s, 0x208, 8u);
    set(s, 0x304, 1u);
    set(s, 0x308, 0x204u);
    set(s, 0x8CC, 0x0801u);
    set(s, 0x1EE8, 1u | 5u << 8);
    set(s, 0x142C, 1u);
    set(s, 0x368, 0x1D00u);
    set(s, 0x220, 0x17u);
    set(s, 0x1FEC, 1u);
    set(s, 0xB40 + 3 * 4, 0x11u);
    set(s, 0xB40 + 9 * 4, 0x10u);
    CHECK(read_key(s, true, key));
    CHECK_EQ(key.control, 0x4Eu);
    CHECK_EQ(key.alpha_test, 0x204u | kAlphaBytes);
    CHECK_EQ(key.fog, 0x801u);
    CHECK_EQ(key.point_sprites, 0x501u);
    CHECK(key.two_sided == 1 && key.flat && key.srgb && key.targets == 7);
    CHECK_EQ(uint32_t(key.plane_coordinates), 1u << 3);
    CHECK_EQ(uint32_t(key.centroid), 1u << 3 | 1u << 9);
    CHECK(read_key(s, false, key));
    CHECK_EQ(key.point_sprites, 0u);                                           // no points are drawn
    set(s, 0x208, 11u);                                                        // four halves
    CHECK(read_key(s, false, key));
    CHECK_EQ(key.alpha_test, 0x204u);
    set(s, 0x308, 0x207u);                                                     // always: no test
    CHECK(read_key(s, false, key));
    CHECK_EQ(key.alpha_test, 0u);
    const uint32_t sets[][2] = {{0, 0}, {1, 1}, {2, 1}, {0x13, 3}, {0x17, 7}, {0x1F, 15}};
    for (const auto& one : sets) {
        set(s, 0x220, one[0]);
        CHECK(read_key(s, false, key));
        CHECK_EQ(key.targets, one[1]);
    }
    // Values that no document has: the key is usable all the same, and the caller hears of it.
    set(s, 0x220, 0x18u);
    CHECK(!read_key(s, false, key));
    CHECK_EQ(key.targets, 1u);
    set(s, 0x220, 1u);
    set(s, 0x8CC, 0x1234u);
    CHECK(!read_key(s, false, key));
    CHECK_EQ(key.fog, 0u);
    set(s, 0x8CC, 0u);
    set(s, 0x308, 0x208u);
    CHECK(!read_key(s, false, key));
    CHECK_EQ(key.alpha_test, 0u);
    set(s, 0x304, 0u);                                                         // of no matter while there is no test
    CHECK(read_key(s, false, key));
}

TEST_CASE(uniforms) {
    const auto state = std::make_unique<State>();
    State& s = *state;
    s.constants[2] = {1, 2, 3, 4};
    set(s, 0xA20, 320.0f);
    set(s, 0xA24, 240.0f);
    set(s, 0xA28, 0.5f);
    set(s, 0xA30, 320.0f);
    set(s, 0xA34, -240.0f);                                                    // as games have it: y goes up
    set(s, 0xA38, 0.5f);
    set(s, 0x1478, 1u | 2u << 12);                                             // plane 0 keeps what is below 0, plane 3 what is not
    set(s, 0x1EE0, 4.0f);
    set(s, 0x1FF8, 0x20u);
    VertexUniforms v;
    v.attributes[3][1] = 77;
    read_uniforms(s, 640, 480, v);
    CHECK(v.constants[2][0] == 1 && v.constants[2][3] == 4 && v.attributes[3][1] == 77 && v.point_size == 4 && v.branch_bits == 0x20);
    CHECK_VEC((Vec4{v.position_scale[0], v.position_scale[1], v.position_scale[2], v.position_scale[3]}), {1, 1, 0.5f, 1});
    CHECK_VEC((Vec4{v.position_offset[0], v.position_offset[1], v.position_offset[2], v.position_offset[3]}), {0, 0, 0.5f, 0});
    CHECK(v.clip_scale[0] == -1 && v.clip_offset[0] == 0 && v.clip_scale[1] == 0 && v.clip_offset[1] == 1 && v.clip_scale[3] == 1 && v.clip_offset[3] == 0);

    // A viewport of 100 x 50 pixels at (20, 10): its corners in the host's space of a target of 640 x 480.
    set(s, 0xA20, 70.0f);
    set(s, 0xA24, 35.0f);
    set(s, 0xA30, 50.0f);
    set(s, 0xA34, -25.0f);
    read_uniforms(s, 640, 480, v);
    CHECK_NEAR(-v.position_scale[0] + v.position_offset[0], 20 / 320.0 - 1, 1e-6);
    CHECK_NEAR(v.position_scale[0] + v.position_offset[0], 120 / 320.0 - 1, 1e-6);
    CHECK_NEAR(v.position_scale[1] + v.position_offset[1], 1 - 10 / 240.0, 1e-6);
    CHECK_NEAR(-v.position_scale[1] + v.position_offset[1], 1 - 60 / 240.0, 1e-6);

    set(s, 0x8D0, 1.5f);
    set(s, 0x8D4, -0.25f);
    set(s, 0x208, 8u);
    set(s, 0x30C, 128u);
    FragmentUniforms f;
    f.window[3] = 9;
    f.units[2].control = 5;
    read_uniforms(s, f);
    CHECK(f.fog[0] == 1.5f && f.fog[1] == -0.25f && f.alpha_reference == 128 / 255.0f && f.window[3] == 9 && f.units[2].control == 5);
    set(s, 0x208, 11u);
    set(s, 0x30C, 0x3800u);
    read_uniforms(s, f);
    CHECK_EQ(f.alpha_reference, 0.5f);
}

// Both stages from one set of registers: a position through the viewport, a colour and a coordinate handed on, a texture, the alpha test.
TEST_CASE(from_registers_to_a_colour) {
    const auto state = std::make_unique<State>();
    State& s = *state;
    VertexCode p;
    for (uint32_t i = 0; i < 4; ++i) p.vec(vp::DP4, O(vp::HPOS, std::string(1, "xyzw"[i])), v(0), c(i));
    p.vec(vp::MOV, O(vp::COL0), v(3));
    p.vec(vp::MOV, O(vp::TEX0, "xy"), v(8)).end();
    const auto words = p.words();
    std::copy(words.begin(), words.end(), s.vertex_program.begin());
    for (uint32_t i = 0; i < 4; ++i) s.constants[i][i] = 1;
    s.constants[3] = {0, 0, 0, 2};
    set(s, 0x1FF4, 1u | 1u << 14);
    set(s, 0x1740, 0x32u);
    set(s, 0x1740 + 3 * 4, 0x44u);
    set(s, 0x1740 + 8 * 4, 0x22u);
    set(s, 0xA20, 320.0f);
    set(s, 0xA24, 240.0f);
    set(s, 0xA30, 320.0f);
    set(s, 0xA34, -240.0f);
    set(s, 0xA38, 1.0f);
    set(s, 0x220, 1u);
    set(s, 0x208, 8u);
    set(s, 0x304, 1u);
    set(s, 0x308, 0x206u);
    set(s, 0x30C, 64u);

    VertexRun vertex;
    for (const uint32_t i : {0u, 3u, 8u}) vertex.key.formats[i] = uint8_t(s[0x1740 + i * 4]);
    read_key(s, vertex.key);
    read_uniforms(s, 640, 480, vertex.uniforms);
    Translated t = translate_vertex(vertex.key);
    CHECK_STR(t.error.c_str(), "");
    vertex.shader = std::move(t.shader);
    // (0.5, -0.5, 0.25); red with half of its alpha; (0.25, 1). In memory they are big-endian; a host's fetch sees their bytes the other way round.
    vertex.in.inputs[0] = {0x0000003F, 0x000000BF, 0x0000803E, 0};
    vertex.in.inputs[3] = {0x800000FF, 0, 0, 0};
    vertex.in.inputs[8] = {0x0000803E, 0x0000803F, 0, 0};
    CHECK(vertex.run());
    CHECK_VEC(vertex.position, {0.5f, -0.5f, 0.25f, 2});
    CHECK_VEC(vertex.at(kVaryingFrontColor), {1, 0, 0, 128 / 255.0f});
    CHECK_VEC(vertex.tex(0), {0.25f, 1, 0, 1});

    FragmentCode f;
    f.op(fp::TEX, H(0), f_in(fp::TEX0)).unit(2);
    f.op(fp::MUL, H(0), H(0), f_in(fp::COL0)).end();
    FragmentRun fragment;
    CHECK(read_key(s, false, fragment.key));
    read_uniforms(s, fragment.uniforms);
    for (const auto& [location, value] : vertex.in.outputs) fragment.in.inputs[location] = value;
    float alpha = 1;
    fragment.sampler([&](const SampleRequest& q) { return Vec4{q.at[0], q.at[1], 0, alpha}; });
    CHECK(fragment.run(f));
    CHECK_VEC(fragment.color(), {0.25f, 0, 0, 0.50195313f});                   // the alpha as a half register holds it
    CHECK(!fragment.in.discarded);
    alpha = 0.25f;
    CHECK(fragment.run());
    CHECK(fragment.in.discarded);
}

TEST_MAIN_BEGIN
RUN(vertex_key);
RUN(fragment_key);
RUN(uniforms);
RUN(from_registers_to_a_colour);
TEST_MAIN_END
