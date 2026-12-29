// What stands around a vertex program: attributes as they lie in memory, the position in the host's clip space, planes, point size, and which outputs go on.
#include "test_shaders_kit.hpp"

using namespace shaders_kit;
using namespace rsx_asm;

namespace {

VertexProgram copy() {
    VertexProgram p;
    p.vec(vp::MOV, O(vp::HPOS), v(0));
    p.vec(vp::MOV, O(vp::TEX0), v(1)).end();
    return p;
}
// The words that a host loads from the bytes of an attribute.
Bits4 loaded(std::vector<uint8_t> bytes) {
    bytes.resize(16);
    Bits4 words{};
    for (uint32_t i = 0; i < 16; ++i) words[i / 4] |= uint32_t(bytes[i]) << (i % 4 * 8);
    return words;
}
Vec4 decoded(uint32_t type, uint32_t count, const std::vector<uint8_t>& bytes) {
    VertexRun r;
    r.key.inputs = 2;
    r.key.formats[1] = uint8_t(type | count << 4);
    r.in.inputs[1] = loaded(bytes);
    const bool good = r.run(copy());
    CHECK(good);
    CHECK_EQ(r.shader.inputs.size(), size_t(1));
    CHECK(good && r.shader.inputs[0].location == 1 && r.shader.inputs[0].semantic_index == 1 && r.shader.inputs[0].component_type == 1);
    return r.tex(0);
}

}  // namespace

TEST_CASE(attributes_in_the_console_s_formats) {
    CHECK_VEC(decoded(2, 3, {0x3F, 0x80, 0, 0, 0xC0, 0, 0, 0, 0x3E, 0x80, 0, 0}), {1, -2, 0.25f, 1});
    CHECK_VEC(decoded(2, 1, {0x3F, 0x80, 0, 0}), {1, 0, 0, 1});
    CHECK_VEC(decoded(2, 4, {0x3F, 0x80, 0, 0, 0xC0, 0, 0, 0, 0x3E, 0x80, 0, 0, 0x40, 0x40, 0, 0}), {1, -2, 0.25f, 3});
    CHECK_VEC(decoded(3, 4, {0x3C, 0, 0xC0, 0, 0x34, 0, 0x7B, 0xFF}), {1, -2, 0.25f, 65504});
    CHECK_VEC(decoded(3, 2, {0x3C, 0, 0xC0, 0}), {1, -2, 0, 1});
    CHECK_VEC(decoded(1, 4, {0x7F, 0xFF, 0x80, 0, 0, 0, 0x40, 0}), {1, -1, 1 / 65535.0f, 32769 / 65535.0f});
    CHECK_VEC(decoded(5, 4, {0x7F, 0xFF, 0x80, 0, 0, 5, 0xFF, 0xFE}), {32767, -32768, 5, -2});
    CHECK_VEC(decoded(5, 2, {0, 7, 0xFF, 0xFF}), {7, -1, 0, 1});
    CHECK_VEC(decoded(4, 4, {255, 0, 51, 102}), {1, 0, 0.2f, 0.4f});
    CHECK_VEC(decoded(7, 4, {255, 0, 51, 102}), {255, 0, 51, 102});
    // 11, 11 and 10 bits: x = 1023, y = -1024, z = 256.
    const uint32_t packed = 0x3FF | 0x400 << 11 | 0x100u << 22;
    CHECK_VEC(decoded(6, 1, {uint8_t(packed >> 24), uint8_t(packed >> 16), uint8_t(packed >> 8), uint8_t(packed)}), {1023 * 32 / 32767.0f, -1024 * 32 / 32767.0f, 256 * 64 / 32767.0f, 1});
}

TEST_CASE(attributes_of_the_host) {
    VertexRun r;
    r.key.inputs = 1;                                                          // 0 is an array, 1 a value
    r.in.inputs[0] = bits(Vec4{1, 2, 3, 4});
    r.attribute(1, {5, 6, 7, 8});
    CHECK(r.run(copy()));
    CHECK_VEC(r.position, {1, 2, 3, 4});
    CHECK_VEC(r.tex(0), {5, 6, 7, 8});
    CHECK(r.shader.inputs.size() == 1 && r.shader.inputs[0].component_type == 3);
    CHECK(r.shader.kind == nue::d3d11x::dxbc::ShaderKind::Vertex);
    CHECK_EQ(r.shader.bindings.size(), size_t(1));
    CHECK_EQ(r.shader.bindings[0].size, uint32_t(sizeof(VertexUniforms)));
}

TEST_CASE(unknown_attribute_format) {
    VertexKey key;
    key.program = copy().words();
    key.inputs = 2;
    key.formats[1] = 0x48;
    CHECK_STR(translate_vertex(key).error.c_str(), "vertex program: attribute format 8");
}

TEST_CASE(the_position_in_the_host_s_space) {
    VertexRun r;
    const float scale[4] = {0.5f, -2, 0.5f, 1}, offset[4] = {0.25f, 1, 0.5f, 0};
    std::copy(scale, scale + 4, r.uniforms.position_scale);
    std::copy(offset, offset + 4, r.uniforms.position_offset);
    r.attribute(0, {4, 3, -2, 2});
    CHECK(r.run(copy()));
    CHECK_VEC(r.position, {4 * 0.5f + 2 * 0.25f, 3 * -2 + 2, -2 * 0.5f + 2 * 0.5f, 2});
}

TEST_CASE(outputs_and_their_mask) {
    VertexProgram p;
    for (uint32_t n = 1; n < 16; ++n) p.vec(vp::MOV, O(n), c(n));
    p.vec(vp::MOV, O(vp::HPOS), v(0)).end();
    // The bit of 0x1FF4, the output register and where the fragment program finds it.
    const struct { uint32_t bit, output, location; } places[] = {
        {0, 1, 0}, {1, 2, 1}, {2, 3, 2}, {3, 4, 3}, {12, 15, 5 + 8}, {13, 6, 5 + 9}, {14, 7, 5}, {15, 8, 6}, {16, 9, 7}, {17, 10, 8}, {18, 11, 9}, {19, 12, 10}, {20, 13, 11}, {21, 14, 12},
    };
    for (const auto& on : places) {
        VertexRun r;
        r.key.output_mask = 1u << on.bit;
        for (uint32_t n = 1; n < 16; ++n) r.constant(n, {float(n), float(n) + 0.25f, float(n) + 0.5f, float(n) + 0.75f});
        CHECK(r.run(p));
        for (const auto& q : places) {
            const float n = float(q.output);
            const Vec4 want = q.bit == on.bit ? Vec4{n, n + 0.25f, n + 0.5f, n + 0.75f} : Vec4{0, 0, 0, 1};
            CHECK_VEC_OF("location " + std::to_string(q.location) + " with bit " + std::to_string(on.bit), r.at(q.location), want);
        }
        CHECK_EQ(r.at(kVaryingFog)[0], 0.0f);
        CHECK(r.in.clip_distance.empty());
        CHECK_EQ(r.in.outputs.size(), size_t(15));
    }
}

TEST_CASE(fog_and_point_size) {
    VertexProgram p;
    p.vec(vp::MOV, O(vp::FOGC, "x"), c(0));
    p.vec(vp::MOV, O(vp::PSIZ, "x"), c(1)).end();
    VertexRun r;
    r.key.output_mask = 1u << 4 | 1u << 5;
    r.constant(0, {0.75f, 0, 0, 0});
    r.constant(1, {12, 0, 0, 0});
    r.uniforms.point_size = 3;
    CHECK(r.run(p));
    CHECK_EQ(r.at(kVaryingFog)[0], 0.75f);
    CHECK_EQ(r.in.point_size, 12.0f);
    r.key.output_mask = 0;
    CHECK(r.run(p));
    CHECK_EQ(r.at(kVaryingFog)[0], 0.0f);
    CHECK_EQ(r.in.point_size, 3.0f);
}

TEST_CASE(clip_planes) {
    VertexProgram p;
    p.vec(vp::MOV, O(vp::HPOS), v(0));
    p.vec(vp::MOV, O(vp::FOGC), c(0));
    p.vec(vp::MOV, O(vp::PSIZ), c(1)).end();
    const auto prepare = [](VertexRun& r) {
        r.key.output_mask = 1u << 4 | 1u << 6 | 1u << 8 | 1u << 9 | 1u << 11;  // planes 0, 2, 3, 5
        r.constant(0, {9, 1, 2, 3});
        r.constant(1, {9, 4, 5, 6});
        for (uint32_t n = 0; n < 6; ++n) { r.uniforms.clip_scale[n] = n == 5 ? -1.0f : 1.0f; r.uniforms.clip_offset[n] = 0; }
        r.uniforms.clip_scale[3] = 0;                                          // off
        r.uniforms.clip_offset[3] = 1;
    };
    VertexRun r;
    prepare(r);
    CHECK(r.run(p));
    CHECK_EQ(r.in.clip_distance.size(), size_t(6));
    CHECK((r.in.clip_distance == std::vector<float>{1, 1, 3, 1, 1, -6}));
    CHECK_EQ(r.at(kVaryingFog)[0], 9.0f);

    VertexRun s;
    prepare(s);
    s.key.clip_in_fragments = true;
    CHECK(s.run(p));
    CHECK(s.in.clip_distance.empty());
    CHECK_VEC(s.at(kVaryingFog), {9, 1, 1, 3});
    CHECK_VEC(s.at(kVaryingClip), {1, 1, -6, 0});
}

TEST_CASE(textures) {
    VertexProgram p;
    p.vec(vp::TXL, O(vp::TEX0), v(0)).unit(2);
    p.vec(vp::TXL, O(vp::TEX0 + 1), v(1)).unit(0).end();
    VertexRun r;
    r.key.textures[2] = kTextureTexels;
    r.key.textures[0] = kTexture3D;
    r.uniforms.texture_scale[2][0] = 1 / 64.0f;
    r.uniforms.texture_scale[2][1] = 1 / 32.0f;
    r.attribute(0, {32, 8, 9, 2});
    r.attribute(1, {0.1f, 0.2f, 0.3f, 4});
    r.in.sample = [](const SampleRequest& q) {
        CHECK(q.has_lod);
        return Vec4{q.at[0], q.at[1], q.dimension == 2 ? q.at[2] : -1, q.lod};
    };
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {0.5f, 0.25f, -1, 2});
    CHECK_VEC(r.tex(1), {0.1f, 0.2f, 0.3f, 4});
    // The buffer, the textures, the samplers, one after the other.
    CHECK_EQ(r.shader.bindings.size(), size_t(5));
    for (uint32_t i = 0; i < r.shader.bindings.size(); ++i) CHECK_EQ(r.shader.bindings[i].binding, i);
    CHECK_EQ(binding_of(r.shader, BindingKind::Texture, 0), 1u);
    CHECK_EQ(binding_of(r.shader, BindingKind::Texture, 2), 2u);
    CHECK_EQ(binding_of(r.shader, BindingKind::Sampler, 2), 4u);
}

TEST_CASE(constants_behind_the_last) {
    VertexProgram p;
    p.vec(vp::MOV, O(vp::TEX0), c(467));
    p.vec(vp::MOV, O(vp::TEX0 + 1), c(468)).end();
    VertexRun r;
    r.constant(467, {1, 2, 3, 4});
    CHECK(r.run(p));
    CHECK_VEC(r.tex(0), {1, 2, 3, 4});
    CHECK_VEC(r.tex(1), {0, 0, 0, 0});
}

TEST_MAIN_BEGIN
RUN(attributes_in_the_console_s_formats);
RUN(attributes_of_the_host);
RUN(unknown_attribute_format);
RUN(the_position_in_the_host_s_space);
RUN(outputs_and_their_mask);
RUN(fog_and_point_size);
RUN(clip_planes);
RUN(textures);
RUN(constants_behind_the_last);
TEST_MAIN_END
