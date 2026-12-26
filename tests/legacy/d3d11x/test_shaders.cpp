#include "common.hpp"
#include <algorithm>

static const ShaderBinding* find(const TranslatedShader& s, BindingKind k, uint32_t slot) {
    for (const ShaderBinding& b : s.bindings) if (b.kind == k && b.slot == slot) return &b;
    return nullptr;
}
static TranslatedShader make(std::span<const std::byte> dxbc, const TranslateOptions& o = {}) {
    TranslatedShader s;
    const TranslateResult r = translate(dxbc, o, s);
    if (!r.ok) std::printf("  %s\n", r.error.c_str());
    CHECK(r.ok); CHECK(well_formed(s));
    return s;
}

TEST_CASE(reads_signatures) {
    dxbc::Shader s;
    CHECK(dxbc::parse(bytes(k_textured_vs), s).ok);
    CHECK(s.kind == dxbc::ShaderKind::Vertex); CHECK_EQ(s.major, 5u);
    CHECK_EQ(s.inputs.size(), size_t(4)); CHECK_EQ(s.outputs.size(), size_t(4));
    CHECK_STR(s.inputs[2].semantic.c_str(), "BLENDINDICES"); CHECK_EQ(s.inputs[2].component_type, 1u);
    CHECK_EQ(dxbc::container_size(bytes(k_textured_vs)), sizeof k_textured_vs);
    // Followed by something else, as shaders in a file are.
    std::vector<std::byte> longer(bytes(k_textured_vs).begin(), bytes(k_textured_vs).end());
    longer.resize(longer.size() + 100, std::byte{0xcd});
    CHECK_EQ(dxbc::container_size(longer), sizeof k_textured_vs); CHECK(dxbc::parse(longer, s).ok);
}

TEST_CASE(bindings_are_dense) {
    const TranslatedShader s = make(bytes(k_textured_ps));
    CHECK_EQ(s.bindings.size(), size_t(3));
    CHECK(find(s, BindingKind::Texture, 0) && find(s, BindingKind::Texture, 116) && find(s, BindingKind::Sampler, 2));
    for (const ShaderBinding& b : s.bindings) CHECK(b.binding < 3);
    CHECK(s.uses_discard); CHECK_EQ(s.color_outputs, 1u); CHECK(!s.writes_depth);
    TranslateOptions o;
    o.first_binding = 40; o.descriptor_set = 2;
    for (const ShaderBinding& b : make(bytes(k_textured_ps), o).bindings) CHECK(b.binding >= 40 && b.binding < 43);
}

TEST_CASE(vertex_shader_inputs) {
    const TranslatedShader s = make(bytes(k_textured_vs));
    CHECK_EQ(s.inputs.size(), size_t(3)); CHECK(s.uses_vertex_id && !s.uses_instance_id);
    CHECK_EQ(s.inputs[1].location, 1u);
    CHECK_EQ(find(s, BindingKind::ConstantBuffer, 0)->size, 80u); CHECK_EQ(find(s, BindingKind::ConstantBuffer, 3)->size, 256u);
}

TEST_CASE(large_constant_buffers_become_storage) {
    TranslateOptions o;
    o.max_uniform_range = 128;
    const TranslatedShader s = make(bytes(k_textured_vs), o);
    CHECK(find(s, BindingKind::ConstantBuffer, 0) && find(s, BindingKind::ConstantBufferStorage, 3));
}

TEST_CASE(every_kind_of_resource) {
    const TranslatedShader s = make(bytes(k_stress_ps));
    CHECK(find(s, BindingKind::Texture, 2)->comparison); CHECK(find(s, BindingKind::Sampler, 1)->comparison && !find(s, BindingKind::Sampler, 0)->comparison);
    CHECK(find(s, BindingKind::TexelBuffer, 6) && find(s, BindingKind::StorageRead, 7) && find(s, BindingKind::StorageRead, 8));
    CHECK_EQ(find(s, BindingKind::StorageRead, 7)->size, 32u);
    CHECK(find(s, BindingKind::Texture, 5)->dim == dxbc::ResourceDim::Texture2DMS && find(s, BindingKind::Texture, 3)->dim == dxbc::ResourceDim::TextureCube);
    CHECK(s.writes_depth); CHECK_EQ(s.color_outputs, 3u);

    const TranslatedShader c = make(bytes(k_compute_cs));
    CHECK_EQ(c.group_size[0], 8u); CHECK_EQ(c.group_size[1], 4u); CHECK_EQ(c.group_size[2], 1u);
    CHECK(find(c, BindingKind::StorageTexture, 2) && find(c, BindingKind::StorageBuffer, 0) && find(c, BindingKind::StorageBuffer, 1));
    CHECK(find(c, BindingKind::StorageCounter, 4) && find(c, BindingKind::StorageCounter, 5) && !find(c, BindingKind::StorageCounter, 0));

    CHECK(make(bytes(k_points_gs)).kind == dxbc::ShaderKind::Geometry);

    const TranslatedShader m = make(bytes(k_multisampled_cs));                       // asks where the samples are
    CHECK(find(m, BindingKind::Texture, 0)->dim == dxbc::ResourceDim::Texture2DMS && find(m, BindingKind::Texture, 127));
}

TEST_CASE(options_change_the_module) {
    TranslateOptions o;
    o.draw_parameters = o.demote_discard = o.names = true;
    CHECK(make(bytes(k_textured_vs), o).spirv != make(bytes(k_textured_vs)).spirv);
    CHECK(make(bytes(k_textured_ps), o).spirv != make(bytes(k_textured_ps)).spirv);
    CHECK(make(bytes(k_stress_ps)).spirv == make(bytes(k_stress_ps)).spirv);
}

// Cut short or with wrong bytes: an error or a module, never a read outside the data (the copy has its exact size, so a sanitizer sees one).
TEST_CASE(damaged_files) {
    TranslatedShader s;
    CHECK(!translate(std::span<const std::byte>{}, {}, s).ok);
    uint32_t seed = 1, refused = 0;
    const auto next = [&] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    for (const auto whole : {bytes(k_textured_ps), bytes(k_stress_ps), bytes(k_compute_cs), bytes(k_points_gs)}) {
        for (size_t n = 0; n < whole.size(); n += 37) {
            const std::vector<std::byte> cut(whole.begin(), whole.begin() + ptrdiff_t(n));
            CHECK(!translate(cut, {}, s).ok);
        }
        for (int i = 0; i < 400; ++i) {
            std::vector<std::byte> bad(whole.begin(), whole.end());
            for (int k = 0; k < 3; ++k) bad[32 + next() % (bad.size() - 32)] = std::byte(next());
            refused += !translate(bad, {}, s).ok;
        }
    }
    CHECK(refused > 0);
}

TEST_MAIN_BEGIN
RUN(reads_signatures);
RUN(bindings_are_dense);
RUN(vertex_shader_inputs);
RUN(large_constant_buffers_become_storage);
RUN(every_kind_of_resource);
RUN(options_change_the_module);
RUN(damaged_files);
TEST_MAIN_END
