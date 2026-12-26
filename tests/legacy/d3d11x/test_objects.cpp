#include "common.hpp"

TEST_CASE(descriptions_are_completed) {
    World w;
    const ResourceId t = w.texture(300, 200, Format::R8G8B8A8_TYPELESS, BindShaderResource | BindRenderTarget, 0, 4);
    CHECK_EQ(w.device.describe(t)->mips, 9u);
    CHECK(!w.device.create_view(t, ViewKind::ShaderResource));                       // typeless: the view has to name a format
    ViewDesc v;
    v.format = Format::R8G8B8A8_UNORM_SRGB; v.dim = ViewDim::Texture2DArray; v.first_mip = 3; v.first_layer = 1;
    const ViewId id = w.device.create_view(t, v);
    CHECK_EQ(w.device.describe(id)->mips, 6u); CHECK_EQ(w.device.describe(id)->layers, 3u); CHECK(w.device.resource_of(id) == t);
    ResourceDesc cube;
    cube.kind = ResourceKind::Texture2D; cube.width = cube.height = 16; cube.layers = 6; cube.misc = MiscTextureCube; cube.format = Format::R16G16B16A16_FLOAT; cube.bind = BindShaderResource | BindRenderTarget;
    const ResourceId c = w.device.create_resource(cube);
    CHECK(w.device.describe(w.device.create_view(c, ViewKind::ShaderResource))->dim == ViewDim::Cube);
    CHECK(w.device.describe(w.device.create_view(c, ViewKind::RenderTarget))->dim == ViewDim::Texture2DArray);
    const ResourceId s = w.buffer(320, BindShaderResource, Usage::Default, MiscStructured, 32);
    CHECK_EQ(w.device.describe(w.device.create_view(s, ViewKind::ShaderResource))->elements, 10u);
}

TEST_CASE(bad_descriptions_are_refused) {
    World w;
    CHECK(!w.buffer(0, BindVertexBuffer)); CHECK(!w.buffer(100, BindConstantBuffer)); CHECK(!w.buffer(64, BindShaderResource, Usage::Default, MiscStructured, 7));
    CHECK(!w.texture(8, 8, Format(500), BindShaderResource)); CHECK(!w.texture(8, 8, Format::R8_UNORM, BindShaderResource, 5)); CHECK(!w.texture(20000, 8, Format::R8_UNORM, BindShaderResource));
    const ResourceId t = w.texture(8, 8, Format::R8G8B8A8_UNORM, BindShaderResource, 2);
    CHECK(!w.device.create_view(t, ViewKind::RenderTarget));
    ViewDesc v;
    v.first_mip = 2; CHECK(!w.device.create_view(t, v));
    v.first_mip = 0; v.format = Format::R16_FLOAT; CHECK(!w.device.create_view(t, v));
    v = {}; v.dim = ViewDim::Buffer; CHECK(!w.device.create_view(t, v)); CHECK(!w.device.create_view({99}, v));
    CHECK(!w.device.create_shader(bytes(k_points_gs)));                              // the renderer says it has no geometry shaders
    GpuCaps caps; caps.geometry_shader = true;
    World g(caps);
    CHECK(bool(g.device.create_shader(bytes(k_points_gs))));
    CHECK_EQ(w.log.size(), size_t(12)); CHECK_EQ(w.device.stats().rejected, uint64_t(12));
}

struct LayoutSpy : NullGpu {
    std::vector<Attribute> seen;
    bool create_layout(LayoutId id, std::span<const Attribute> a) override { seen.assign(a.begin(), a.end()); return NullGpu::create_layout(id, a); }
};
TEST_CASE(layouts_meet_the_shader_by_name) {
    LayoutSpy gpu;
    Device device(gpu);
    std::vector<InputElement> e = {{"BLENDINDICES", 0, Format::R8G8B8A8_UINT, 1, kAll, true, 2}, {"Position", 0, Format::R32G32B32_FLOAT, 0}, {"COLOR", 0, Format::R8_UNORM, 0}, {"texcoord", 0, Format::R16G16_FLOAT, 0}};
    CHECK(bool(device.create_layout(e, bytes(k_textured_vs))));
    CHECK_EQ(gpu.seen.size(), size_t(3));                                            // COLOR is not read
    CHECK_EQ(gpu.seen[0].location, 0u); CHECK_EQ(gpu.seen[0].offset, 0u);
    CHECK_EQ(gpu.seen[1].location, 1u); CHECK_EQ(gpu.seen[1].offset, 16u);           // after 12 + 1 bytes, aligned to 4
    CHECK_EQ(gpu.seen[2].slot, 1u); CHECK(gpu.seen[2].per_instance); CHECK_EQ(gpu.seen[2].step, 2u);
    e.pop_back();
    CHECK(!device.create_layout(e, bytes(k_textured_vs)));
}

TEST_CASE(objects_live_while_they_are_used) {
    World w;
    w.scene();
    Context& c = w.device.immediate();
    const uint32_t resources = w.device.stats().alive[ObjectKind::Resource];
    w.device.destroy(w.image);
    w.device.present(w.target_image, 0);
    CHECK_EQ(w.device.stats().alive[ObjectKind::Resource], resources);               // a view of it is left
    w.device.destroy(w.image_view);
    w.device.present(w.target_image, 0);
    CHECK_EQ(w.device.stats().alive[ObjectKind::Resource], resources);               // bound
    c.set_shader_resources(Stage::Pixel, 0, std::vector<ViewId>(1));
    c.set_shader_resources(Stage::Pixel, 116, std::vector<ViewId>(1));
    w.device.present(w.target_image, 0);
    w.device.present(w.target_image, 0);
    CHECK_EQ(w.device.stats().alive[ObjectKind::Resource], resources - 1); CHECK(!w.device.describe(w.image));
    w.device.destroy(w.image); w.device.destroy(w.image);                            // twice is harmless
}

TEST_CASE(lists_keep_what_they_name) {
    World w;
    w.scene();
    auto d = w.device.create_deferred();
    w.bind(*d); d->draw({3});
    w.device.immediate().clear_state();
    w.device.destroy(w.ps);
    const uint32_t shaders = w.device.stats().alive[ObjectKind::Shader];
    w.device.present(w.target_image, 0);
    CHECK_EQ(w.device.stats().alive[ObjectKind::Shader], shaders);                   // a recording is open that began before
    const ListId l = w.device.finish(*d);
    w.device.present(w.target_image, 0);
    CHECK_EQ(w.device.stats().alive[ObjectKind::Shader], shaders);
    w.device.immediate().execute(l, false);
    CHECK_EQ(w.device.stats().draws, uint64_t(1));
    w.device.destroy(l);
    w.device.present(w.target_image, 0);
    CHECK_EQ(w.device.stats().alive[ObjectKind::Shader], shaders - 1);
}

TEST_CASE(placed_resources_use_the_callers_memory) {
    World w;
    std::vector<std::byte> memory(256);
    ResourceDesc d;
    d.width = 256; d.bind = BindVertexBuffer;
    const ResourceId r = w.device.create_placed(d, {memory});
    memory[3] = std::byte{9};
    CHECK_EQ(int(w.gpu.memory(r)[3]), 9); CHECK(!w.device.create_placed(d, Placement{}));
}

TEST_MAIN_BEGIN
RUN(descriptions_are_completed);
RUN(bad_descriptions_are_refused);
RUN(layouts_meet_the_shader_by_name);
RUN(objects_live_while_they_are_used);
RUN(lists_keep_what_they_name);
RUN(placed_resources_use_the_callers_memory);
TEST_MAIN_END
