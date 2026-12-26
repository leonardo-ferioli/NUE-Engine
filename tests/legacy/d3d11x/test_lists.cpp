#include "common.hpp"
#include <thread>

// One of every context call, for whoever is listening.
static void everything(World& w, Context& c, QueryId q, uint64_t* done) {
    c.clear_state();
    w.bind(c);
    const ConstantRange part{w.frame, 4, 8};
    c.set_constant_buffers(Stage::Pixel, 2, {&part, 1});
    const SamplerId s{};
    c.set_samplers(Stage::Pixel, 2, {&s, 1});
    c.set_blend({}, {0.5f, 0.25f, 1, 0}, 0xff); c.set_depth({}, 9); c.set_raster({});
    const Rect r{1, 2, 3, 4};
    c.set_scissors({&r, 1});
    const Mapped m = c.map(w.frame, 0, MapType::WriteDiscard);
    CHECK_EQ(m.bytes.size(), size_t(256));
    if (!m.bytes.empty()) std::fill(m.bytes.begin(), m.bytes.end(), std::byte{0x11});
    c.unmap(w.frame, 0);
    c.begin_query(q);
    c.draw({36, 2, 6, 1, -5, true}); c.draw({3}); c.draw_indirect(w.vertices, 32, false);
    c.end_query(q);
    c.clear_color(w.target, {1, 2, 3, 4}); c.clear_depth(w.depth, ClearDepth | ClearStencil, 0.5f, 3);
    const std::vector<uint32_t> words(8, 0xabcdef01);
    const Box box{32, 0, 0, 64, 1, 1};
    c.update(w.palette, 0, &box, data_of(words)); c.update(w.palette, 0, nullptr, data_of(words));
    c.copy_resource(w.palette, w.frame); c.copy_region(w.palette, 0, 0, 0, 0, w.frame, 0, &box); c.resolve(w.target_image, 0, w.target_image, 0, Format::R8G8B8A8_UNORM);
    c.generate_mips(w.image_view); c.hint(Hint::FlushCaches, 5); c.write_when_done(done, 3); c.flush();
    c.set_unordered_views(Stage::Compute, 1, std::vector<ViewId>(2), std::vector<uint32_t>{0, kAll});
}

TEST_CASE(a_replayed_stream_makes_the_same_calls) {
    World a, b;
    a.scene(); b.scene();
    const QueryId qa = a.device.create_query(QueryType::Occlusion), qb = b.device.create_query(QueryType::Occlusion);
    uint64_t da = 0, db = 0;
    everything(a, a.device.immediate(), qa, &da);
    Recorder r(b.device);
    everything(b, r, qb, &db);
    CHECK_EQ(db, uint64_t(0));
    const CommandStream s = r.take();
    CHECK(s.commands > 30); CHECK(replay(s.bytes, b.device.immediate()));
    CHECK_EQ(a.gpu.hash(), b.gpu.hash()); CHECK_EQ(a.gpu.calls(), b.gpu.calls()); CHECK_EQ(db, uint64_t(3));
    CHECK(r.take().bytes.empty());
}

TEST_CASE(damaged_streams_stop) {
    World w;
    w.scene();
    uint64_t done = 0;
    Recorder r(w.device);
    r.draw({3}); r.set_shader(Stage::Pixel, w.ps); r.clear_color(w.target, {}); everything(w, r, {}, &done);
    const std::vector<std::byte> good = r.take().bytes;
    Recorder sink(w.device);
    for (size_t n = 1; n < good.size(); n += 5) replay(std::span(good).first(n), sink);
    CHECK(!replay(std::span(good).first(13), sink));
    std::vector<std::byte> bad = good;
    bad[0] = std::byte{200};
    CHECK(!replay(bad, sink));
    uint32_t seed = 7;
    for (int i = 0; i < 3000; ++i) {   // into a recorder: nothing a stream says may be dereferenced on the way
        bad = good;
        for (int k = 0; k < 2; ++k) { seed = seed * 1664525u + 1013904223u; bad[(seed >> 8) % bad.size()] = std::byte(seed >> 24); }
        replay(bad, sink);
    }
    CHECK(true);
}

TEST_CASE(lists_and_state) {
    World w;
    w.scene();
    Context& c = w.device.immediate();
    auto d = w.device.create_deferred();
    d->draw({3});                                                    // nothing bound: a list does not see the state it is executed with
    w.bind(*d); d->draw({3});
    const ListId l = w.device.finish(*d);
    c.execute(l, true);
    CHECK_EQ(w.device.stats().draws, uint64_t(1)); CHECK(w.device.state().stage(Stage::Vertex).shader == w.vs);
    c.execute(l, false);
    CHECK_EQ(w.device.stats().draws, uint64_t(2)); CHECK(!w.device.state().stage(Stage::Vertex).shader); CHECK(w.device.state().topology == Topology::Undefined);
    c.execute({77}, true);
    CHECK_EQ(w.device.stats().lists, uint64_t(2));
}

TEST_CASE(lists_that_continue) {
    // What a console title does: state once, then lists that only say what changes. The same drawings as without lists.
    World a, b;
    a.scene(); b.scene();
    a.bind(a.device.immediate()); b.bind(b.device.immediate());
    const PipelineState before = b.device.state();
    const ViewId stand_in = b.device.create_view(b.device.create_resource({.kind = ResourceKind::Texture2D, .width = 1, .height = 1, .format = Format::R8G8B8A8_UNORM, .bind = BindRenderTarget}), ViewKind::RenderTarget);
    CHECK(stand_in);
    auto d = b.device.create_deferred({.continues = true, .own_targets = false});
    d->set_render_targets({&stand_in, 1}, {});
    d->set_topology(Topology::TriangleStrip); d->draw({3});
    const ListId l = b.device.finish(*d);
    for (int i = 0; i < 2; ++i) {                                    // the second finds what the first found, restored or not
        b.device.immediate().execute(l, i != 0);
        CHECK(b.device.state().targets == before.targets); CHECK(b.device.state().depth_target == before.depth_target);
        CHECK(b.device.state().topology == before.topology); CHECK(b.device.state().stage(Stage::Pixel).shader == before.stage(Stage::Pixel).shader);
        a.device.immediate().set_topology(Topology::TriangleStrip); a.device.immediate().draw({3}); a.device.immediate().set_topology(before.topology);
    }
    CHECK_EQ(b.device.stats().draws, uint64_t(2)); CHECK_EQ(a.device.stats().draws, uint64_t(2)); CHECK_EQ(b.device.stats().rejected, uint64_t(0));
    // A list that begins with ClearState still draws to the caller's targets: those it sets afterwards are stand-ins as well.
    struct Targets : NullGpu {
        std::array<ViewId, kTargets> seen{}; ViewId depth;
        void draw(const PipelineState& s, uint32_t dirty, const DrawArgs& x) override { seen = s.targets; depth = s.depth_target; NullGpu::draw(s, dirty, x); }
    } gpu;
    Device device{gpu};
    Scene scene{device};
    scene.scene();
    auto clears = device.create_deferred({.continues = true, .own_targets = false});
    clears->clear_state();
    clears->set_shader(Stage::Vertex, scene.vs); clears->set_topology(Topology::TriangleList);
    clears->set_render_targets({&scene.image_view, 1}, {}); clears->draw({3});
    device.immediate().execute(device.finish(*clears), false);
    CHECK(gpu.seen[0] == scene.target); CHECK(gpu.depth == scene.depth);

    b.device.immediate().set_render_targets({&stand_in, 1}, {});     // the caller itself can still change them
    CHECK(b.device.state().targets[0] == stand_in);
    auto own = b.device.create_deferred({.continues = true});
    own->set_render_targets(before.targets, before.depth_target); own->clear_state();
    b.device.immediate().execute(b.device.finish(*own), false);
    CHECK(b.device.state().targets[0] == stand_in); CHECK(b.device.state().topology == before.topology);
}

TEST_CASE(inherited_bindings) {
    // Direct: the list takes the frame constants and the texture the immediate context has when it is executed.
    World a, b;
    a.scene(); b.scene();
    a.device.immediate().draw({3});
    auto d = b.device.create_deferred();
    b.bind(*d);
    const ConstantRange none{};
    d->set_constant_buffers(Stage::Vertex, 0, {&none, 1});
    d->inherit(BindingClass::ConstantBuffer, Stage::Vertex, 0, Stage::Vertex, 0);
    d->inherit(BindingClass::ShaderResource, Stage::Pixel, 0, Stage::Pixel, 116);
    d->draw({3});
    b.device.immediate().execute(b.device.finish(*d), true);
    CHECK_EQ(a.gpu.hash(), b.gpu.hash());
}

TEST_CASE(maps_of_a_deferred_context) {
    World w;
    w.scene();
    auto d = w.device.create_deferred();
    CHECK(d->map(w.frame, 0, MapType::WriteNoOverwrite, false).bytes.empty()); CHECK(d->map(w.frame, 0, MapType::Read, false).bytes.empty());
    CHECK_EQ(d->rejected(), 2u);
    Mapped m = d->map(w.frame, 0, MapType::WriteDiscard, false);
    m.bytes[0] = std::byte{1};
    d->unmap(w.frame, 0);
    m = d->map(w.frame, 0, MapType::WriteNoOverwrite, false);
    m.bytes[1] = std::byte{2};
    d->unmap(w.frame, 0);
    w.device.immediate().execute(w.device.finish(*d), true);
    CHECK_EQ(int(w.gpu.memory(w.frame)[0]), 1); CHECK_EQ(int(w.gpu.memory(w.frame)[1]), 2);
}

TEST_CASE(recording_on_threads) {
    World one, many;
    one.scene(); many.scene();
    const auto record = [](World& w, Recorder& r, uint32_t n) {
        w.bind(r);
        for (uint32_t i = 0; i < 200; ++i) { const Mapped m = r.map(w.frame, 0, MapType::WriteDiscard, false); m.bytes[0] = std::byte(i + n); r.unmap(w.frame, 0); r.draw({3 + n, 1, i}); }
    };
    std::vector<std::unique_ptr<Recorder>> r;
    for (uint32_t i = 0; i < 4; ++i) r.push_back(many.device.create_deferred());
    std::vector<std::thread> t;
    std::vector<ListId> lists(4);
    for (uint32_t i = 0; i < 4; ++i) t.emplace_back([&, i] { record(many, *r[i], i); lists[i] = many.device.finish(*r[i]); });
    for (std::thread& x : t) x.join();
    for (uint32_t i = 0; i < 4; ++i) {
        many.device.immediate().execute(lists[i], true);
        auto d = one.device.create_deferred();
        record(one, *d, i);
        one.device.immediate().execute(one.device.finish(*d), true);
    }
    CHECK_EQ(one.gpu.hash(), many.gpu.hash()); CHECK_EQ(many.device.stats().draws, uint64_t(800));
}

TEST_MAIN_BEGIN
RUN(a_replayed_stream_makes_the_same_calls);
RUN(damaged_streams_stop);
RUN(lists_and_state);
RUN(lists_that_continue);
RUN(inherited_bindings);
RUN(maps_of_a_deferred_context);
RUN(recording_on_threads);
TEST_MAIN_END
