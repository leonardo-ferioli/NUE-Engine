// Resources in the game's memory over a renderer that only knows its own.
#include "common.hpp"
#include "nue_legacy/d3d11x/placed_gpu.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <cstring>

using namespace nue::d3d11x;
using namespace d3d11x_test;

struct PlacedWorld {
    NullGpu gpu;
    PlacedGpu placed{gpu};
    Device device{placed};
    Scene scene{device};
};

TEST_CASE(constants_follow_the_memory) {
    PlacedWorld w;
    w.scene.scene();
    std::vector<std::byte> memory(256, std::byte{1});
    ResourceDesc d;
    d.width = 256; d.bind = BindConstantBuffer;
    const ResourceId r = w.device.create_placed(d, {memory});
    CHECK(bool(r));
    const ConstantRange range{r};
    Context& c = w.device.immediate();
    c.set_constant_buffers(Stage::Vertex, 0, {&range, 1});
    c.draw({3});
    CHECK_EQ(int(w.gpu.memory(r)[200]), 1);
    memory[200] = std::byte{9};                        // no call says so
    c.draw({3}); c.draw({3});
    CHECK_EQ(int(w.gpu.memory(r)[200]), 9);
    CHECK_EQ(w.placed.stats().constant_uploads, uint64_t(2));
    CHECK(!w.device.create_placed(d, Placement{}));
}

TEST_CASE(textures_lose_their_tiles) {
    PlacedWorld w;
    w.scene.scene();
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = 256; d.height = 128; d.mips = 3; d.format = Format::R8G8B8A8_UNORM; d.bind = BindShaderResource;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Thin2D, l));
    std::vector<std::byte> memory(l.size);
    std::vector<uint32_t> level0(256 * 128), level2(64 * 32);
    for (size_t i = 0; i < level0.size(); ++i) level0[i] = uint32_t(i * 7919);
    for (size_t i = 0; i < level2.size(); ++i) level2[i] = uint32_t(i * 104729);
    tiling::write_slice(l, 0, 0, 0, memory.data(), reinterpret_cast<const std::byte*>(level0.data()), 1024);
    const ResourceId r = w.device.create_placed(d, {memory, tiling::Thin2D});
    const ViewId v = w.device.create_view(r, ViewKind::ShaderResource);
    CHECK(r && v);
    const TranslatedShader* ps = w.device.describe(w.scene.ps);
    uint32_t slot = 0;
    for (const ShaderBinding& b : ps->bindings) if (b.kind == BindingKind::Texture) slot = b.slot;
    Context& c = w.device.immediate();
    c.set_shader_resources(Stage::Pixel, slot, {&v, 1});
    c.draw({3});
    CHECK(!std::memcmp(w.gpu.memory(r).data(), level0.data(), 1024 * 128));
    tiling::write_slice(l, 0, 2, 0, memory.data(), reinterpret_cast<const std::byte*>(level2.data()), 256);
    c.draw({3});
    const size_t at = subresource_layout(d, 2).offset;
    CHECK(std::memcmp(w.gpu.memory(r).data() + at, level2.data(), 256 * 32) != 0);   // nobody said that the memory changed
    w.placed.memory_changed();
    c.draw({3}); c.draw({3});
    CHECK(!std::memcmp(w.gpu.memory(r).data() + at, level2.data(), 256 * 32));
    CHECK_EQ(w.placed.stats().uploads, uint64_t(4)); CHECK_EQ(w.placed.stats().checks, uint64_t(2));
}

TEST_CASE(filling_a_depth_plane_clears_it) {
    PlacedWorld w;
    ResourceDesc d;
    d.kind = ResourceKind::Texture2D; d.width = d.height = 1024; d.format = Format::R32_TYPELESS; d.bind = BindShaderResource | BindDepthStencil;
    tiling::Layout l;
    CHECK(tiling::compute(d, tiling::Depth2D0, l));
    std::vector<std::byte> memory(l.size + 64);
    const ResourceId r = w.device.create_placed(d, {memory, tiling::Depth2D0});
    ViewDesc v;
    v.kind = ViewKind::DepthStencil; v.format = Format::D32_FLOAT;
    CHECK(bool(w.device.create_view(r, v)));
    uint64_t calls = w.gpu.calls();
    CHECK(w.placed.fill_depth(memory.data() + l.planes[1].offset, l.planes[1].size, 0xfffffff0)); CHECK_EQ(w.gpu.calls(), calls);       // HTILE: nothing to do
    CHECK(w.placed.fill_depth(memory.data(), l.planes[0].size, 0x3f800000)); CHECK_EQ(w.gpu.calls(), calls + 1);
    CHECK(!w.placed.fill_depth(memory.data() + l.size, 64, 0)); CHECK(!w.placed.fill_depth(&calls, 8, 0));
    CHECK_EQ(w.placed.stats().uploads, uint64_t(0));
}

TEST_MAIN_BEGIN
RUN(constants_follow_the_memory);
RUN(textures_lose_their_tiles);
RUN(filling_a_depth_plane_clears_it);
TEST_MAIN_END
