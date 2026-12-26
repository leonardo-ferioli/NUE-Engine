// Items 6 and 9 of docs/NUE_BGFX.md: the order of commands, lists from several threads, fences, queries, lifetime, and the way to bgfx.
#include "d3d_test.h"

#include <chrono>
#include <thread>

namespace {

constexpr uint32_t kWhite = 0xffffffffu, kBlack = 0xff000000u;

struct Steps {
    Shader cs{SHADER(Compute, step_comp, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::StorageBuffer, 0, 1, 0, Dim::Buffer)})};
    Buffer data{buffer_of(std::vector<uint32_t>(16, 1), BufferUse::Storage)};
    View uav{view(data, ViewKind::Storage)};
    void bind_all(d3d::CommandList* l) {
        d3d::setShader(l, Stage::Compute, cs);
        d3d::View* v = uav;
        d3d::setStorage(l, true, 0, 1, &v);
    }
    void step(d3d::CommandList* l, uint32_t k) {                                    // v = v * 3 + k
        const UVec4 c = {k, 0, 0, 0};
        constants(l, Stage::Compute, 0, &c, sizeof(c));
        d3d::dispatch(l, 1, 1, 1);
    }
};

}  // namespace

// Each dispatch reads what the one before wrote, inside a list, between lists of one submission, and between submissions.
TEST_CASE(recorded_order) {
    Steps s;
    uint32_t want = 1;
    std::vector<List> lists;
    std::vector<d3d::CommandList*> raw;
    for (uint32_t i = 0; i < 4; ++i) {
        lists.emplace_back(d3d::createCommandList("steps"));
        raw.push_back(lists.back());
        d3d::begin(raw.back());
        s.bind_all(raw.back());
        for (uint32_t k = 0; k < 5; ++k) { s.step(raw.back(), i * 5 + k); want = want * 3 + i * 5 + k; }
        d3d::end(raw.back());
    }
    d3d::submit(raw.data(), 2);
    d3d::submit(raw[2]);
    d3d::wait(d3d::submit(raw[3]));
    CHECK_EQ(read<uint32_t>(s.data.p)[15], want);
    // The same list once more, twice in one submission and once in another.
    d3d::CommandList* twice[2] = {raw[3], raw[3]};
    d3d::submit(twice, 2);
    d3d::wait(d3d::submit(raw[3]));
    for (int n = 0; n < 3; ++n) for (uint32_t k = 15; k < 20; ++k) want = want * 3 + k;
    CHECK_EQ(read<uint32_t>(s.data.p)[0], want);
}

// A list goes on after a flush with everything bound.
TEST_CASE(flush_and_keep_state) {
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 8, 8));
    View v(view(t, ViewKind::Color));
    Buffer vb(buffer(256, BufferUse::Constant)), pb(buffer(256, BufferUse::Constant));
    const Vec4 white = {1, 1, 1, 1};
    s.begin({v}, nullptr, 8, 8);
    const float black[4] = {0, 0, 0, 1};
    d3d::clearColor(s.list, v, black);
    d3d::updateBuffer(s.list, pb, 0, 16, &white);
    d3d::setConstantBuffer(s.list, Stage::Vertex, 0, vb);
    d3d::setConstantBuffer(s.list, Stage::Pixel, 0, pb);
    d3d::Serial last = 0;
    for (uint32_t i = 0; i < 8; i += 2) {
        const Vec4 c[2] = {{-1 + i * 0.25f, -1, -0.75f + i * 0.25f, 1}, {0.5f, 0, 0, 0}};
        d3d::updateBuffer(s.list, vb, 0, sizeof(c), c);
        d3d::draw(s.list, 6);
        d3d::end(s.list);
        const d3d::Serial serial = d3d::submit(s.list);
        CHECK(serial > last);
        last = serial;
        d3d::begin(s.list, true);
    }
    d3d::end(s.list);
    CHECK_EQ(d3d::getLastSubmitted(), last);
    CHECK(d3d::wait(last) && d3d::isComplete(last) && d3d::isComplete(0));
    const std::vector<uint32_t> px = read<uint32_t>(t);
    int wrong = 0;
    for (uint32_t i = 0; i < 64; ++i) wrong += px[i] != (i % 2 ? kBlack : kWhite);
    CHECK_EQ(wrong, 0);
}

// Four threads record at once, with textures and pipelines that they make themselves; one thread submits.
TEST_CASE(threads) {
    constexpr uint32_t kThreads = 4, kRounds = 6;
    Scene shared;                                                                   // its shaders are used by all
    Texture t(target(Format::RGBA32Float, 64, 64));
    View v(view(t, ViewKind::Color));
    std::vector<List> lists;
    for (uint32_t i = 0; i < kThreads; ++i) lists.emplace_back(d3d::createCommandList("thread"));
    for (uint32_t round = 0; round < kRounds; ++round) {
        std::vector<std::thread> threads;
        std::vector<int> bad(kThreads, 0);
        for (uint32_t i = 0; i < kThreads; ++i) threads.emplace_back([&, i] {
            d3d::CommandList* l = lists[i];
            Shader fetch(SHADER(Pixel, fetch_frag, {bind(BindingType::ConstantBuffer, 0, 0), bind(BindingType::Texture, uint8_t(i), 1)}));
            const std::vector<Vec4> texels(64 * 64, Vec4{float(round), float(i), 0, 1});
            Texture mine(texture_with(Format::RGBA32Float, 64, 64, texels.data()));
            View mv(view(mine, ViewKind::Sampled));
            d3d::RasterDesc rd;
            rd.scissor = true; rd.depthBias = int32_t(round);                      // a pipeline of its own each round
            Own<d3d::RasterState> raster(d3d::createRasterState(rd));
            bad[i] = !fetch || !mine || !mv;
            d3d::begin(l);
            d3d::View* c = v; d3d::View* r = mv;
            d3d::setTargets(l, 1, &c, nullptr);
            const d3d::Viewport vp = {0, 0, 64, 64, 0, 1};
            d3d::setViewports(l, 1, &vp);
            d3d::setRasterState(l, raster);
            d3d::setShader(l, Stage::Vertex, shared.quad);
            d3d::setShader(l, Stage::Pixel, fetch);
            d3d::setTextures(l, Stage::Pixel, i, 1, &r);
            for (int32_t row = 0; row < 16; ++row) {
                const d3d::ScissorRect sr = {0, int32_t(i) * 16 + row, 64, int32_t(i) * 16 + row + 1};
                d3d::setScissors(l, 1, &sr);
                const Vec4 q[2] = {kFull, {0.5f, 0, 0, 0}};
                constants(l, Stage::Vertex, 0, q, sizeof(q));
                const IVec4 at = {0, 0, 0, 0};
                constants(l, Stage::Pixel, 0, &at, sizeof(at));
                d3d::draw(l, 6);
            }
            d3d::end(l);
        });                                                                         // what the thread made is destroyed before the list runs: the list keeps it alive
        for (std::thread& th : threads) th.join();
        for (int b : bad) CHECK_EQ(b, 0);
        d3d::CommandList* all[kThreads];
        for (uint32_t i = 0; i < kThreads; ++i) all[i] = lists[i];
        d3d::submit(all, kThreads);
    }
    d3d::waitIdle();
    const std::vector<Vec4> px = read<Vec4>(t);
    int wrong = 0;
    for (uint32_t y = 0; y < 64; ++y) for (uint32_t x = 0; x < 64; ++x) wrong += !(px[y * 64 + x] == Vec4{float(kRounds - 1), float(y / 16), 0, 1});
    CHECK_EQ(wrong, 0);
}

// Threads that submit on their own at the same time.
TEST_CASE(submits_from_threads) {
    std::vector<std::thread> threads;
    std::vector<uint32_t> result(4);
    for (uint32_t i = 0; i < 4; ++i) threads.emplace_back([&result, i] {
        Steps s;
        List l(d3d::createCommandList("own"));
        for (uint32_t k = 0; k < 20; ++k) {
            d3d::begin(l);
            s.bind_all(l);
            s.step(l, i);
            d3d::end(l);
            d3d::submit(l);
        }
        Buffer rb(buffer(64, 0, nullptr, d3d::Memory::Readback));
        d3d::begin(l);
        d3d::copyBuffer(l, rb, 0, s.data, 0, 64);
        d3d::end(l);
        d3d::wait(d3d::submit(l));
        result[i] = static_cast<const uint32_t*>(d3d::getPointer(rb))[3];
    });
    for (std::thread& t : threads) t.join();
    for (uint32_t i = 0; i < 4; ++i) {
        uint32_t want = 1;
        for (int k = 0; k < 20; ++k) want = want * 3 + i;
        CHECK_EQ(result[i], want);
    }
}

TEST_CASE(fences) {
    Steps s;
    List l(d3d::createCommandList());
    const d3d::Serial before = d3d::getLastSubmitted();
    CHECK(d3d::isComplete(before) || d3d::wait(before));
    d3d::begin(l);
    s.bind_all(l);
    for (uint32_t i = 0; i < 2000; ++i) s.step(l, 1);
    d3d::end(l);
    const d3d::Serial serial = d3d::submit(l);
    CHECK(!d3d::isComplete(serial + 1));                                            // not submitted yet
    const bool early = d3d::wait(serial, 0);
    CHECK(early == false || d3d::isComplete(serial));
    CHECK(d3d::wait(serial));
    CHECK(d3d::isComplete(serial));
}

TEST_CASE(occlusion_queries) {
    Scene s;
    Texture t(target(Format::RGBA8Unorm, 8, 8)), d(target(Format::D32, 8, 8)), other(target(Format::RGBA8Unorm, 8, 8));
    View v(view(t, ViewKind::Color)), dv(view(d, ViewKind::Depth)), ov(view(other, ViewKind::Color));
    Query all(d3d::createQuery(d3d::QueryType::Occlusion)), half(d3d::createQuery(d3d::QueryType::Occlusion)), none(d3d::createQuery(d3d::QueryType::Occlusion)), empty(d3d::createQuery(d3d::QueryType::Occlusion));
    uint64_t n = 0;
    CHECK(!d3d::getQueryResult(all, &n, true));                                     // never used
    const Vec4 red = {1, 0, 0, 1};
    s.begin({v}, dv, 8, 8);
    d3d::clearDepth(s.list, dv, d3d::ClearFlag::Depth, 1, 0);
    d3d::beginQuery(s.list, all);
    s.rect({-1, -1, 0, 1}, red, 0.25f);                                             // 32
    d3d::beginQuery(s.list, half);                                                  // one query inside another
    s.rect(kFull, red, 0.5f);                                                       // 32, the left half is hidden
    d3d::View* c = ov;
    d3d::setTargets(s.list, 1, &c, nullptr);                                        // another pass while both count
    s.rect({0, 0, 1, 1}, red);                                                      // 16
    d3d::endQuery(s.list, half);
    s.rect({0, 0, 1, 1}, red);                                                      // 16
    d3d::endQuery(s.list, all);
    c = v;
    d3d::setTargets(s.list, 1, &c, dv);
    d3d::beginQuery(s.list, none);
    s.rect(kFull, red, 0.9f);
    d3d::endQuery(s.list, none);
    d3d::beginQuery(s.list, empty);
    d3d::endQuery(s.list, empty);
    CHECK(run(s.list));
    const bool precise = d3d::getCaps().features & Feature::PreciseOcclusion;
    CHECK(d3d::getQueryResult(all, &n, true));
    CHECK(precise ? n == 96 : n != 0);
    CHECK(d3d::getQueryResult(half, &n, true));
    CHECK(precise ? n == 48 : n != 0);
    CHECK(d3d::getQueryResult(none, &n));
    CHECK_EQ(n, uint64_t(0));
    CHECK(d3d::getQueryResult(empty, &n));
    CHECK_EQ(n, uint64_t(0));
    // Used again: the new result replaces the old one.
    s.begin({v}, nullptr, 8, 8);
    d3d::beginQuery(s.list, none);
    s.rect({0, 0, 1, 1}, red);
    d3d::endQuery(s.list, none);
    CHECK(run(s.list));
    CHECK(d3d::getQueryResult(none, &n, true));
    CHECK(precise ? n == 16 : n != 0);
}

TEST_CASE(timestamps_and_markers) {
    if (!(d3d::getCaps().features & Feature::Timestamps)) { std::printf("  no timestamps: skipped\n"); return; }
    Query a(d3d::createQuery(d3d::QueryType::Timestamp)), b(d3d::createQuery(d3d::QueryType::Timestamp));
    Steps s;
    List l(d3d::createCommandList());
    d3d::begin(l);
    d3d::beginMarker(l, "steps");
    d3d::endQuery(l, a);
    s.bind_all(l);
    for (uint32_t i = 0; i < 500; ++i) s.step(l, 1);
    d3d::endQuery(l, b);
    d3d::endMarker(l);
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(run(l));
    const double cpu = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count();
    uint64_t ta = 0, tb = 0;
    CHECK(d3d::getQueryResult(a, &ta, true) && d3d::getQueryResult(b, &tb, true));
    CHECK(tb > ta);
    CHECK(double(tb - ta) < cpu * 1.5);                                             // the same unit as the CPU's clock
}

// Objects may go while the GPU still uses them, and lists while they run.
TEST_CASE(destroy_while_in_use) {
    for (uint32_t i = 0; i < 100; ++i) {
        Scene s;
        const std::vector<uint32_t> texels(64, i);
        Texture t(target(Format::RGBA8Unorm, 8, 8)), src(texture_with(Format::RGBA8Unorm, 8, 8, texels.data()));
        View v(view(t, ViewKind::Color));
        Buffer b(buffer(4096, 0, nullptr, d3d::Memory::Readback));
        s.begin({v}, nullptr, 8, 8);
        s.rect(kFull, {1, 0, 0, 1});
        d3d::copyResource(s.list, t, src);
        d3d::copyTextureToBuffer(s.list, b, 0, 32, 0, t, 0);
        d3d::end(s.list);
        d3d::submit(s.list);
        if (i % 25 == 24) {
            d3d::waitIdle();
            CHECK_EQ(static_cast<const uint32_t*>(d3d::getPointer(b))[63], i);
        }
    }
    d3d::waitIdle();
}

// Transient memory in bulk, and that old recordings give theirs back.
TEST_CASE(memory_comes_back) {
    List l(d3d::createCommandList());
    d3d::Stats stats;
    uint64_t after_warm_up = 0;
    for (uint32_t i = 0; i < 60; ++i) {
        d3d::begin(l);
        for (uint32_t k = 0; k < 20; ++k) {
            d3d::Transient t = d3d::allocTransient(l, 100000);
            CHECK(t.data && t.offset % 256 == 0);
            std::memset(t.data, 1, 100000);
        }
        d3d::end(l);
        d3d::wait(d3d::submit(l));
        d3d::getStats(&stats);
        if (i == 20) after_warm_up = stats.gpuMemory;
    }
    CHECK(stats.gpuMemory <= after_warm_up);
}

// Writes that the caller says do not collide need no barrier between them.
TEST_CASE(storage_overlap) {
    Steps s;
    List l(d3d::createCommandList());
    auto barriers = [&](bool overlap) {
        d3d::Stats a, b;
        d3d::getStats(&a);
        d3d::begin(l);
        s.bind_all(l);
        if (overlap) d3d::beginStorageOverlap(l);
        for (uint32_t i = 0; i < 10; ++i) s.step(l, 1);
        if (overlap) d3d::endStorageOverlap(l);
        CHECK(run(l));
        d3d::getStats(&b);
        return b.barriers - a.barriers;
    };
    const uint64_t ordered = barriers(false), free = barriers(true);
    CHECK(ordered >= 9);
    CHECK(free <= 2);
}

// The levels of a texture, each made from the one before by a dispatch that sees all of them: only with setReadWhileWritten. The first level alone, which no dispatch
// writes, is read through a second view.
TEST_CASE(read_while_written) {
    Shader cs(SHADER(Compute, halve_comp, {bind(BindingType::Texture, 0, 0, 0, Dim::Tex2DArray), bind(BindingType::Texture, 1, 2, 0, Dim::Tex2DArray),
        bind(BindingType::StorageTexture, 0, 1, 0, Dim::Tex2DArray)}));
    CHECK(cs != nullptr);
    List l(d3d::createCommandList("levels"));
    for (const bool allowed : {false, true, false}) {
        d3d::TextureDesc td = desc2d(Format::RGBA32Float, 8, 8, TextureFlag::Sampled | TextureFlag::Storage, 4, 2);
        Texture t(d3d::createTexture(td));
        View all(view(t, ViewKind::Sampled, Dim::Tex2DArray));
        d3d::ViewDesc td0;
        td0.dim = Dim::Tex2DArray; td0.mips = 1;
        View top(d3d::createView(t, td0));
        std::vector<View> levels;
        for (uint32_t mip = 0; mip < 4; ++mip) {
            d3d::ViewDesc vd;
            vd.kind = ViewKind::Storage; vd.dim = Dim::Tex2DArray; vd.mip = mip;
            levels.emplace_back(d3d::createView(t, vd));
            CHECK(levels.back() != nullptr);
        }
        CHECK(all != nullptr); CHECK(top != nullptr);
        d3d::setReadWhileWritten(l, allowed);
        d3d::begin(l);
        for (uint32_t layer = 0; layer < 2; ++layer) {
            std::vector<Vec4> px(64);
            for (uint32_t i = 0; i < 64; ++i) px[i] = {float(i), float(layer + 1), 1, 1};
            d3d::updateTexture(l, t, layer * 4, nullptr, px.data(), 8 * 16, 0);
        }
        d3d::setShader(l, Stage::Compute, cs);
        d3d::View* v[] = {all, top};
        d3d::setTextures(l, Stage::Compute, 0, 2, v);
        for (uint32_t mip = 1; mip < 4; ++mip) {
            d3d::View* to = levels[mip];
            d3d::setStorage(l, true, 0, 1, &to);
            d3d::dispatch(l, 8u >> mip, 8u >> mip, 2);
        }
        CHECK(run(l));
        for (uint32_t layer = 0; layer < 2; ++layer) {
            const Vec4 last = read<Vec4>(t.p, layer * 4 + 3)[0];
            CHECK((last == (allowed ? Vec4{31.5f, float(layer + 1), 1, 1} : Vec4{0, 0, 0, 1})));
        }
    }
}

// A pixel shader that counts into a storage buffer, across two passes.
TEST_CASE(storage_in_pixel_shader) {
    if (!(d3d::getCaps().features & Feature::GraphicsStorage)) { std::printf("  no storage in the pixel shader: skipped\n"); return; }
    Scene s;
    Shader count(SHADER(Pixel, count_frag, {bind(BindingType::StorageBuffer, 3, 0, 0, Dim::Buffer)}));
    CHECK(count != nullptr);
    Buffer b(buffer_of(std::vector<uint32_t>(4, 0), BufferUse::Storage));
    View uav(view(b, ViewKind::Storage));
    s.begin({}, nullptr, 8, 8);                                                     // no target at all: the viewport says how large it is
    d3d::setShader(s.list, Stage::Pixel, count);
    d3d::View* u = uav;
    d3d::setStorage(s.list, false, 3, 1, &u);
    s.rect(kFull);
    s.rect({0, 0, 1, 1});
    CHECK(run(s.list));
    CHECK_EQ(read<uint32_t>(b.p)[0], 80u);
}

// A picture made here is a bgfx texture there: bgfx copies it and reads it back.
TEST_CASE(shared_with_bgfx) {
    Texture t(target(Format::RGBA8Unorm, 16, 16, 1, 1, TextureFlag::Shared));
    View v(view(t, ViewKind::Color));
    const bgfx::TextureHandle there = d3d::getBgfxTexture(t);
    CHECK(bgfx::isValid(there));
    const bgfx::TextureHandle back = bgfx::createTexture2D(16, 16, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    std::vector<uint32_t> px(256);
    for (uint32_t round = 0; round < 3; ++round) {
        Scene s;
        s.begin({v}, nullptr, 16, 16);
        const float blue[4] = {0, 0, 1, 1};
        d3d::clearColor(s.list, v, blue);
        s.rect({-1, -1, 0, 1}, {1, round * 0.5f, 0, 1});
        d3d::end(s.list);
        d3d::submit(s.list);
        bgfx::TextureRegion from, to;
        from.init(there);
        to.init(back);
        bgfx::blit(0, to, from);
        const uint32_t ready = bgfx::read(to, px.data());
        uint32_t frame = bgfx::frame();
        while (frame < ready) frame = bgfx::frame();
        CHECK_NEAR(px[0] >> 8 & 0xff, round * 127.5, 1);
        CHECK_EQ(px[0] & 0xff, 0xffu);
        CHECK_EQ(px[15], 0xffff0000u);
    }
    bgfx::destroy(back);
    bgfx::destroy(there);
    bgfx::frame();
    bgfx::frame();
    d3d::waitIdle();
}

static void cases() {
    RUN(recorded_order);
    RUN(flush_and_keep_state);
    RUN(threads);
    RUN(submits_from_threads);
    RUN(fences);
    RUN(occlusion_queries);
    RUN(timestamps_and_markers);
    RUN(destroy_while_in_use);
    RUN(memory_comes_back);
    RUN(storage_overlap);
    RUN(read_while_written);
    RUN(storage_in_pixel_shader);
    RUN(shared_with_bgfx);
}
D3D_TEST_MAIN(cases)
