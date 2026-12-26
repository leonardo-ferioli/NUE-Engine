// The same work through the console's interface and through Level A has to reach the renderer as the same calls: the null renderer's hash says so.
#include "title.hpp"
#include "nue_legacy/d3d11x/tiling.hpp"
#include <thread>

using namespace d3d11x_test;

static void same(const Title& t, const Direct& d) { CHECK_EQ(t.gpu.calls(), d.gpu.calls()); CHECK_EQ(t.gpu.hash(), d.gpu.hash()); }
static uint64_t pack(uint32_t high, uint32_t low) { return uint64_t(high) << 32 | low; }

TEST_CASE(draws) {
    Title t; Direct d;
    t.scene(); d.scene.scene();
    same(t, d);
    Context& c = d.device.immediate();
    void* const x = t.context;
    t.on(x, 14, 3u, 6u); c.draw({3, 1, 6});
    same(t, d);
    t.on(x, 13, pack(36, 12), -5); c.draw({36, 1, 12, 0, -5, true});
    t.on(x, 21, pack(36, 12), pack(2, uint32_t(-7)), 4u); c.draw({36, 4, 12, 2, -7, true});
    t.on(x, 22, 3u, pack(5, 9), 8u); c.draw({3, 8, 9, 5});
    same(t, d);
    t.topology(x, 6); t.on(x, 14, 4u, 0u); c.set_topology(Topology::TriangleStrip); c.draw({4});
    same(t, d);
    const float colour[4] = {0.25f, 0.5f, 0.75f, 1};
    t.on(x, 50, t.target, colour); c.clear_color(d.scene.target, {0.25f, 0.5f, 0.75f, 1});
    t.on(x, 53, t.depth, 3u, 0.5f, 7u); c.clear_depth(d.scene.depth, 3, 0.5f, 7);
    same(t, d);
    const xo::BlendDescAbi blend{0, 0, {{1, 5, 6, 1, 2, 1, 1, 7, {}}}};
    const xo::DepthDescAbi depth{1, 0, 4, 1, 0xf0, 0x0f, {}, {1, 2, 3, 8}, {4, 5, 6, 3}};
    const xo::RasterDescAbi raster{3, 2, 1, 4, 0.5f, 1.5f, 1, 1, 0, 0};
    void *b = t.create(20, &blend), *s = t.create(21, &depth), *r = t.create(22, &raster);
    const BlendId bd = d.device.create_blend(xo::convert(blend)); const DepthId sd = d.device.create_depth(xo::convert(depth)); const RasterId rd = d.device.create_raster(xo::convert(raster));
    const float factor[4] = {1, 2, 3, 4};
    const Rect rect{1, 2, 30, 40};
    t.on(x, 35, b, factor, 0xffu); t.on(x, 36, s, 9u); t.on(x, 43, r); t.on(x, 45, 1u, &rect);
    c.set_blend(bd, {1, 2, 3, 4}, 0xff); c.set_depth(sd, 9); c.set_raster(rd); c.set_scissors({&rect, 1});
    t.on(x, 14, 3u, 0u); c.draw({3});
    same(t, d);
    // what the title can read back
    void *got[4] = {}; float f[4]; uint32_t mask = 0, reference = 0, n = 16; Rect rects[16];
    t.on(x, 91, &got[0], f, &mask); t.on(x, 92, &got[1], &reference); t.on(x, 94, &got[2]); t.on(x, 96, &n, rects);
    CHECK_EQ(got[0], b); CHECK_EQ(got[1], s); CHECK_EQ(got[2], r); CHECK_EQ(mask, 0xffu); CHECK_EQ(reference, 9u); CHECK_EQ(n, 1u); CHECK(rects[0] == rect && f[3] == 4);
    CHECK_EQ(t.release(b), 1u);
    void *target = nullptr, *dsv = nullptr;
    t.on(x, 89, 1u, &target, &dsv); CHECK_EQ(target, t.target); CHECK_EQ(dsv, t.depth); t.release(target); t.release(dsv);
    t.on(x, 110); c.clear_state();
    CHECK_EQ(xo::stats().draws, uint64_t(6));
}

TEST_CASE(memory_and_copies) {
    Title t; Direct d;
    t.scene(); d.scene.scene();
    Context& c = d.device.immediate();
    void* const x = t.context;
    xo::MappedAbi m{};
    CHECK_EQ(t.on<HResult>(x, 15, t.frame, 0u, 4u, 0u, &m), abi::S_Ok);
    std::memset(m.data, 0x5a, 256);
    t.on(x, 16, t.frame, 0u);
    const Mapped dm = c.map(d.scene.frame, 0, MapType::WriteDiscard);
    std::memset(dm.bytes.data(), 0x5a, 256); c.unmap(d.scene.frame, 0);
    same(t, d);
    std::vector<uint32_t> words(64, 0x01020304);
    t.on(x, 48, t.palette, 0u, static_cast<void*>(nullptr), words.data(), 0u, 0u); c.update(d.scene.palette, 0, nullptr, data_of(words));
    const Box part{16, 0, 0, 48, 1, 1};
    t.on(x, 48, t.palette, 0u, &part, words.data(), 0u, 0u); c.update(d.scene.palette, 0, &part, {std::as_bytes(std::span(words)).first(32)});
    std::vector<std::byte> blocks(4 * 4 * 8, std::byte{7});
    const Box corner{0, 0, 0, 16, 16, 1};
    t.on(x, 48, t.image, 0u, &corner, blocks.data(), 32u, 0u); c.update(d.scene.image, 0, &corner, {blocks, 32, 0});
    t.on(x, 47, t.palette, t.frame); c.copy_resource(d.scene.palette, d.scene.frame);
    t.on(x, 46, t.palette, 0u, 32u, 0u, 0u, t.frame, 0u, &part); c.copy_region(d.scene.palette, 0, 32, 0, 0, d.scene.frame, 0, &part);
    t.on(x, 54, t.image_view); c.generate_mips(d.scene.image_view);
    same(t, d);

    void* dma = nullptr;
    const uint32_t desc[2] = {1, 0x10000};
    CHECK_EQ(t.method<HResult>(t.device, 59, desc, &dma), abi::S_Ok);
    t.method(dma, 9, t.palette, t.frame, 0u); c.copy_resource(d.scene.palette, d.scene.frame);
    const uint64_t fence = t.method<uint64_t>(dma, 16, 0u); d.device.insert_fence();
    t.method(dma, 18); c.flush();
    CHECK_EQ(t.method<uint32_t>(t.device, 60, fence), 0u);
    same(t, d);
    t.method(dma, 22, words.data(), uint64_t(16), 0xfeedf00du);
    CHECK_EQ(words[3], 0xfeedf00du); CHECK_EQ(words[4], 0x01020304u);
    CHECK(t.method<HResult>(dma, 24, words.data(), words.data(), 8u, 0u) < 0);
    CHECK_EQ(t.release(dma), 0u);
}

TEST_CASE(fences_queries_and_end_of_pipe) {
    Title t;
    t.gpu.set_fences_done(false);
    const uint64_t fence = t.on<uint64_t>(t.context, 154, 0u);
    CHECK(fence != 0); CHECK_EQ(t.method<uint32_t>(t.device, 60, fence), 1u);
    t.gpu.finish_fences();
    CHECK_EQ(t.method<uint32_t>(t.device, 60, fence), 0u);
    t.gpu.set_fences_done(true);
    uint32_t words[2] = {1, 2};
    t.on(t.context, 214, &words[0], 77u);
    CHECK_EQ(words[0], 77u); CHECK_EQ(words[1], 2u);
    const xo::QueryDescAbi d{1, 0};
    void* q = t.create(24, &d);
    CHECK_EQ(t.method<uint32_t>(q, 8), 8u);
    t.on(t.context, 27, q); t.on(t.context, 28, q);
    uint64_t samples = 0;
    CHECK(t.on<HResult>(t.context, 29, q, &samples, 8u, 0u) >= 0);
    CHECK_EQ(t.release(q), 0u);
}

TEST_CASE(fast_resources) {
    Title t; Direct d;
    t.scene(); d.scene.scene();
    Context& c = d.device.immediate();
    uint8_t list[60];
    const auto put = [&](size_t i, uint32_t what, void* object, uint64_t extra) { std::memcpy(list + 20 * i, &what, 4); std::memcpy(list + 20 * i + 4, &object, 8); std::memcpy(list + 20 * i + 12, &extra, 8); };
    put(0, 0x80u << 24 | 4u << 16 | 3u << 8 | 1, t.image_view, 0);
    put(1, 0x90u << 24 | 0u << 16 | 5u << 8 | 1, t.palette, 0);
    put(2, 0x91u << 24 | 6u << 16 | 1u << 8 | 1, t.vertices, uint64_t(12) << 48 | 256);
    t.on(t.context, 209, list, list + 60);
    c.set_shader_resources(Stage::Pixel, 3, {&d.scene.image_view, 1});
    const ConstantRange k{d.scene.palette};
    c.set_constant_buffers(Stage::Vertex, 5, {&k, 1});
    const VertexBuffer v{d.scene.vertices, 12, 256};
    c.set_vertex_buffers(1, {&v, 1});
    t.on(t.context, 14, 3u, 0u); c.draw({3});
    same(t, d);
    void* seen = nullptr;
    t.on(t.context, 73, 3u, 1u, &seen); CHECK_EQ(seen, t.image_view); t.release(seen);
    CHECK(t.on<void*>(t.context, 208) != nullptr);
}

TEST_CASE(deferred_contexts) {
    Title t; Direct d;
    t.scene(); d.scene.scene();
    void* deferred = t.create(27, 0x60000u);
    CHECK_EQ(t.on<uint32_t>(deferred, 112), 1u);
    auto recorder = d.device.create_deferred({.continues = true, .own_targets = false});
    t.bind(t.context); d.scene.bind(d.device.immediate());
    void* list = nullptr;
    std::thread([&] {                               // recorded on another thread, as titles do
        t.bind(deferred);
        t.on(deferred, 156, 4u, 2u, 0u, 3u);        // pixel slot 2 takes what the vertex shader has in slot 3
        t.on(deferred, 14, 3u, 0u); t.on(deferred, 14, 6u, 0u);
        CHECK_EQ(t.on<HResult>(deferred, 114, 0u, &list), abi::S_Ok);
    }).join();
    d.scene.bind(*recorder);
    recorder->inherit(BindingClass::ConstantBuffer, Stage::Pixel, 2, Stage::Vertex, 3);
    recorder->draw({3}); recorder->draw({6});
    const ListId want = d.device.finish(*recorder);
    t.on(t.context, 58, list, 0u); d.device.immediate().execute(want, false);
    same(t, d);
    t.release(t.image_view);                        // the list still names it
    t.on(t.context, 58, list, 0u); d.device.immediate().execute(want, false);
    same(t, d);
    CHECK_EQ(t.release(list), 0u); CHECK_EQ(t.release(deferred), 0u);
}

TEST_CASE(placed_resources) {
    Title t; Direct d;
    t.scene(); d.scene.scene();
    Context& c = d.device.immediate();
    std::vector<std::byte> constants(256, std::byte{3});
    const xo::BufferDescAbi b{256, 1, 4, 0, 0, 0, 0, 0};
    void* placed = t.create(62, &b, constants.data());
    const xo::Texture2DDescAbi i{256, 256, 1, 1, 28, 1, 0, 0, 8, 0, 0, 0, 0};
    tiling::Layout l;
    CHECK(tiling::compute(xo::convert(i), tiling::Thin2D, l));
    std::vector<std::byte> texels(l.size, std::byte{9});
    void* texture = t.create(64, &i, uint32_t(tiling::Thin2D), 0u, texels.data());
    void* view = t.create(7, texture, static_cast<void*>(nullptr));
    const ResourceId pd = d.device.create_placed(xo::convert(b), {constants}), td = d.device.create_placed(xo::convert(i), {texels, tiling::Thin2D});
    const ViewId vd = d.device.create_view(td, ViewKind::ShaderResource);
    const auto frame = [&] {
        t.on(t.context, 8, 0u, 1u, &placed); t.on(t.context, 9, 0u, 1u, &view); t.on(t.context, 14, 3u, 0u);
        const ConstantRange r{pd};
        c.set_constant_buffers(Stage::Vertex, 0, {&r, 1}); c.set_shader_resources(Stage::Pixel, 0, {&vd, 1}); c.draw({3});
    };
    frame();
    same(t, d);
    std::fill(texels.begin(), texels.end(), std::byte{44});
    t.on(t.context, 152, 0u, static_cast<void*>(nullptr), uint64_t(0)); d.placed.memory_changed(); c.hint(Hint::FlushCacheRange, 0);
    frame();
    same(t, d);
    CHECK_EQ(xo::stats().texture_uploads, uint64_t(2));
}

// What the console's GPU notes about multisampled textures, and titles read in their shaders.
TEST_CASE(notes_of_the_gpu) {
    Title t;
    const xo::Texture2DDescAbi d{480, 270, 1, 1, 10, 4, 0, 0, 0x28, 0, 0, 0, 0};
    void* colours = t.create(5, &d, static_cast<void*>(nullptr));
    const xo::ViewDescAbi v{62, 4, {0, 1}};
    void *mask = t.create(7, colours, &v), *owner = nullptr;
    t.method(mask, 8, &owner); CHECK_EQ(owner, colours); t.release(owner);
    xo::ViewDescAbi seen{};
    t.method(mask, 9, &seen); CHECK_EQ(seen.format, 62u); CHECK_EQ(seen.dim, 4u);
    CHECK_EQ(t.release(colours), 0u); CHECK_EQ(t.release(mask), 0u);

    const auto word = [&](uint32_t misc, uint32_t index) {
        const xo::BufferDescAbi b{4096, 0, 8, 0, misc, 0, 0, 0};
        t.create(3, &b, static_cast<void*>(nullptr));
        uint32_t w = 1;
        std::memcpy(&w, t.gpu.memory({index}).data() + 4092, 4);
        return w;
    };
    const uint32_t next = 3;                        // the first two are the colours and the mask
    CHECK_EQ(word(0x20020, next), 0xfffff30fu); CHECK_EQ(word(0x20, next + 1), 0u);
}

TEST_CASE(lifetimes) {
    Title t;
    t.scene();
    CHECK_EQ(t.release(t.image), 0u);               // the view keeps it
    void* owner = nullptr;
    t.method(t.image_view, 8, &owner); CHECK_EQ(owner, t.image); CHECK_EQ(t.release(owner), 0u);
    CHECK_EQ(t.release(t.image_view), 0u);          // the context keeps the view
    t.on(t.context, 73, 0u, 1u, &owner); CHECK_EQ(owner, t.image_view); CHECK_EQ(t.release(owner), 0u);
    t.on(t.context, 14, 3u, 0u);
    void* none[128] = {};
    t.on(t.context, 9, 0u, 128u, none);
    void* const others[] = {t.vs, t.ps, t.layout, t.frame, t.palette, t.vertices, t.indices, t.target_image, t.depth_image, t.target, t.depth};
    for (void* o : others) CHECK_EQ(t.release(o), 0u);
    t.on(t.context, 110);
}

TEST_MAIN_BEGIN
    RUN(draws);
    RUN(memory_and_copies);
    RUN(fences_queries_and_end_of_pipe);
    RUN(fast_resources);
    RUN(deferred_contexts);
    RUN(placed_resources);
    RUN(notes_of_the_gpu);
    RUN(lifetimes);
TEST_MAIN_END
