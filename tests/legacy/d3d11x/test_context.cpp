#include "common.hpp"
#include <algorithm>

TEST_CASE(same_calls_same_hash) {
    World a, b;
    for (World* w : {&a, &b}) { w->scene(); w->device.immediate().draw({36, 1, 0, 0, 0, true}); w->device.present(w->target_image, 1); }
    CHECK(a.log.empty()); CHECK_EQ(a.gpu.hash(), b.gpu.hash()); CHECK(a.gpu.calls() > 10);
    a.device.immediate().draw({36, 1, 0, 0, 0, true}); b.device.immediate().draw({36, 1, 0, 0, 1, true});
    CHECK(a.gpu.hash() != b.gpu.hash());
}

TEST_CASE(stale_bindings_do_not_count) {
    World a, b;
    a.scene(); b.scene();
    b.device.immediate().set_shader_resources(Stage::Pixel, 50, {&b.image_view, 1});   // the shader does not read t50
    a.device.immediate().draw({3}); b.device.immediate().draw({3});
    CHECK_EQ(a.gpu.hash(), b.gpu.hash());
}

TEST_CASE(draws_that_cannot_run) {
    World w;
    Context& c = w.device.immediate();
    c.draw({3}); c.dispatch(1, 1, 1);
    CHECK_EQ(w.device.stats().draws, uint64_t(0)); CHECK_EQ(w.device.stats().rejected, uint64_t(2));
    w.scene();
    c.set_index_buffer({}, IndexSize::Bits16, 0);
    c.draw({3, 1, 0, 0, 0, true});
    c.draw({0}); c.draw({3, 0});
    CHECK_EQ(w.device.stats().draws, uint64_t(0));
    c.draw({3});
    CHECK_EQ(w.device.stats().draws, uint64_t(1));
    c.set_samplers(Stage::Pixel, 15, std::vector<SamplerId>(4));                       // three past the end
    CHECK_EQ(w.device.stats().rejected, uint64_t(4));
}

TEST_CASE(maps_updates_and_copies) {
    World w;
    Context& c = w.device.immediate();
    const ResourceId a = w.buffer(64, BindVertexBuffer, Usage::Dynamic), b = w.buffer(64, BindVertexBuffer);
    const Mapped m = c.map(a, 0, MapType::WriteDiscard);
    CHECK_EQ(m.bytes.size(), size_t(64));
    for (size_t i = 0; i < 64; ++i) m.bytes[i] = std::byte(i);
    c.unmap(a, 0);
    const Box part{16, 0, 0, 32, 1, 1};
    c.copy_region(b, 0, 40, 0, 0, a, 0, &part);
    CHECK_EQ(int(w.gpu.memory(b)[40]), 16); CHECK_EQ(int(w.gpu.memory(b)[55]), 31); CHECK_EQ(int(w.gpu.memory(b)[56]), 0);
    c.copy_resource(b, a);
    CHECK(std::ranges::equal(w.gpu.memory(a), w.gpu.memory(b)));
    CHECK(c.map(a, 1, MapType::Read).bytes.empty()); CHECK(c.map({999}, 0, MapType::Read).bytes.empty());

    const ResourceId t = w.texture(8, 8, Format::R8G8B8A8_UNORM, BindShaderResource, 2);
    std::vector<uint32_t> texels(12);
    for (size_t i = 0; i < 12; ++i) texels[i] = uint32_t(100 + i);
    const Box box{1, 1, 0, 3, 3, 1};
    c.update(t, 1, &box, data_of(texels, 16));
    const auto mip = std::span(reinterpret_cast<const uint32_t*>(w.gpu.memory(t).data() + 256), 16);
    CHECK_EQ(mip[5], 100u); CHECK_EQ(mip[6], 101u); CHECK_EQ(mip[9], 104u); CHECK_EQ(mip[4], 0u); CHECK_EQ(mip[7], 0u);
}

// Counts how often each dirty bit reaches the renderer: a draw must not swallow what only a dispatch needs, and the other way round.
struct DirtySpy : NullGpu {
    uint32_t drawn = 0, dispatched = 0;
    void draw(const PipelineState&, uint32_t dirty, const DrawArgs&) override { drawn = dirty; }
    void dispatch(const PipelineState&, uint32_t dirty, uint32_t, uint32_t, uint32_t) override { dispatched = dirty; }
};
TEST_CASE(dirty_bits_reach_both_kinds_of_work) {
    DirtySpy gpu;
    Device device(gpu);
    Scene s(device);
    s.scene();
    Context& c = device.immediate();
    const uint32_t compute = DirtyStage << uint32_t(Stage::Compute), pixel = DirtyStage << uint32_t(Stage::Pixel);
    c.set_shader(Stage::Compute, device.create_shader(bytes(k_compute_cs)));
    c.draw({3}); c.dispatch(1, 1, 1); c.draw({3}); c.dispatch(1, 1, 1);
    CHECK(!(gpu.drawn & (pixel | DirtyTargets | DirtyPixelStorage))); CHECK(!(gpu.dispatched & (compute | DirtyComputeStorage)));
    const ViewId v{12345};
    c.set_shader_resources(Stage::Compute, 0, {&v, 1}); c.set_unordered_views(Stage::Compute, 0, {&v, 1}, {}); c.set_shader_resources(Stage::Pixel, 3, {&v, 1});
    c.draw({3}); CHECK(gpu.drawn & pixel);
    c.dispatch(1, 1, 1); CHECK((gpu.dispatched & (compute | DirtyComputeStorage)) == (compute | DirtyComputeStorage));
    c.set_topology(Topology::LineList); c.dispatch(1, 1, 1); c.draw({3}); CHECK(gpu.drawn & DirtyFixed);
    c.draw({3}); CHECK(!(gpu.drawn & (DirtyFixed | pixel)));
}

TEST_CASE(hints_are_counted_and_dropped) {
    World w;
    const uint64_t before = w.gpu.hash();
    w.device.immediate().hint(Hint::FlushCaches, 1); w.device.immediate().hint(Hint::WaitUntilIdle, 0);
    CHECK_EQ(w.gpu.hash(), before); CHECK_EQ(w.device.stats().hints, uint64_t(2));
}

TEST_CASE(fences_and_queries) {
    World w;
    w.scene();
    w.gpu.set_fences_done(false);
    const uint64_t first = w.device.insert_fence(), second = w.device.insert_fence();
    uint64_t slot = 0;
    w.device.immediate().write_when_done(&slot, 7);
    CHECK(second > first); CHECK(w.device.fence_pending(first)); CHECK_EQ(slot, uint64_t(0));
    w.device.wait_fence(second);
    CHECK(!w.device.fence_pending(second)); CHECK_EQ(slot, uint64_t(7));
    const QueryId q = w.device.create_query(QueryType::Occlusion);
    Context& c = w.device.immediate();
    c.begin_query(q); c.draw({3}); c.draw({3}); c.end_query(q);
    uint64_t n = 0;
    CHECK(w.device.query_result(q, std::as_writable_bytes(std::span(&n, 1)))); CHECK_EQ(n, uint64_t(2));
}

TEST_CASE(clears_need_the_right_view) {
    World w;
    w.scene();
    Context& c = w.device.immediate();
    const uint64_t calls = w.gpu.calls();
    c.clear_color(w.target, {1, 0, 0, 1}); c.clear_depth(w.depth, ClearDepth, 1, 0);
    CHECK_EQ(w.gpu.calls(), calls + 2);
    c.clear_color(w.depth, {}); c.clear_depth(w.target, ClearDepth, 1, 0); c.clear_storage(w.target, {}, false);
    CHECK_EQ(w.gpu.calls(), calls + 2); CHECK_EQ(w.device.stats().rejected, uint64_t(3));
}

TEST_MAIN_BEGIN
RUN(same_calls_same_hash);
RUN(stale_bindings_do_not_count);
RUN(draws_that_cannot_run);
RUN(maps_updates_and_copies);
RUN(dirty_bits_reach_both_kinds_of_work);
RUN(hints_are_counted_and_dropped);
RUN(fences_and_queries);
RUN(clears_need_the_right_view);
TEST_MAIN_END
