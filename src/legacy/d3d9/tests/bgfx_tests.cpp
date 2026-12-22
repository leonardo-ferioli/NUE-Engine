// nue_bgfx_tests: the bgfx adapter on bgfx's Noop renderer (no window, no GPU): BgfxOptions::external_init, where bgfx belongs to someone else
// (the engine's nue_gfx in MANAGED mode) and the adapter must neither initialise nor shut it down, and must give back every object it made.
#include "nue/bgfx_gpu.hpp"
#include "layer/fixed_function.hpp"
#include "nue/shader/d3d9_to_spirv.hpp"
#include "shader_container.hpp"
#include "pass_plan.hpp"
#include <filesystem>
#include <bgfx/bgfx.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace nue;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static gpu::BgfxOptions noop_options(bool external) {
    gpu::BgfxOptions o;
    o.renderer = gpu::Renderer::noop;
    o.window = nullptr;
    o.window_width = 64; o.window_height = 64;
    o.single_threaded = true;
    o.external_init = external;
    return o;
}

// some work through the adapter: a texture with data, a static vertex buffer, the back buffer, a presented frame
static void use(gpu::BgfxGpu& g) {
    auto t = g.create_texture(16, 16, 1, gpu::Format::rgba8, false, false, 1);
    CHECK(bool(t));
    if (t) {
        std::vector<std::byte> pixels(16 * 16 * 4, std::byte{0x7F});
        g.update_texture(t.value, 0, 0, nullptr, Bytes(pixels.data(), pixels.size()), 16 * 4);
    }
    std::vector<std::byte> vertices(256, std::byte{1});
    auto b = g.create_static_buffer(Bytes(vertices.data(), vertices.size()), gpu::BufferKind::vertex);
    CHECK(bool(b));
    CHECK(g.resize(64, 64) == Status::ok);
    g.set_window_size(96, 96);
    g.present(0);
}

static void test_external_init_leaves_bgfx_alive() {
    bgfx::Init init;
    init.type = bgfx::RendererType::Noop;
    init.swapChain.width = 64; init.swapChain.height = 64;
    bgfx::renderFrame();   // single threaded, as the adapter does it
    CHECK(bgfx::init(init));
    const bgfx::Stats before = *bgfx::getStats();
    const uint16_t textures_before = before.numTextures, programs_before = before.numPrograms;
    for (int round = 0; round < 2; ++round) {   // two adapters in a row on the same bgfx (a device released and created again)
        std::string error;
        auto g = gpu::create_bgfx_gpu(noop_options(true), error);
        CHECK(g != nullptr);
        if (!g) std::printf("  error: %s\n", error.c_str());
        if (!g) break;
        CHECK(std::strcmp(g->stats().renderer_name, "Noop") == 0);
        use(*g);
        g.reset();   // must not shut bgfx down
        CHECK(bgfx::getRendererType() == bgfx::RendererType::Noop);
        bgfx::frame();   // destructions are applied at the next frame
        CHECK(bgfx::getStats()->numTextures == textures_before);
        CHECK(bgfx::getStats()->numPrograms == programs_before);
        const bgfx::Stats* now = bgfx::getStats();
        std::printf("  round %d: textures %u (before %u), programs %u (%u), vertex buffers %u (%u), frame buffers %u (%u), uniforms %u (%u), shaders %u (%u), layouts %u (%u)\n", round,
                    now->numTextures, before.numTextures, now->numPrograms, before.numPrograms, now->numVertexBuffers, before.numVertexBuffers, now->numFrameBuffers, before.numFrameBuffers,
                    now->numUniforms, before.numUniforms, now->numShaders, before.numShaders, now->numVertexLayouts, before.numVertexLayouts);
        CHECK(now->numVertexBuffers == before.numVertexBuffers);
        CHECK(now->numFrameBuffers == before.numFrameBuffers);
    }
    bgfx::shutdown();
}

static void test_own_init_still_works() {
    std::string error;
    auto g = gpu::create_bgfx_gpu(noop_options(false), error);   // the dll's own path: the adapter initialises and shuts down bgfx
    CHECK(g != nullptr);
    if (!g) std::printf("  error: %s\n", error.c_str());
    if (g) use(*g);
    g.reset();   // shuts bgfx down: a new init must work again
    bgfx::Init init;
    init.type = bgfx::RendererType::Noop;
    bgfx::renderFrame();
    CHECK(bgfx::init(init));
    bgfx::shutdown();
}

// views stay below BgfxOptions::view_limit (the engine's upscalers and interface use 240..255): with a limit of 8, passes 0..5 get views, the
// rest of the frame's passes, copies and read-backs are dropped and counted, present still draws (views 6 and 7), and the next frame starts again
static void test_view_limit() {
    auto o = noop_options(false);
    o.view_limit = 8;
    std::string error;
    auto g = gpu::create_bgfx_gpu(o, error);
    CHECK(g != nullptr);
    if (!g) { std::printf("  error: %s\n", error.c_str()); return; }
    auto t = g->create_texture(16, 16, 1, gpu::Format::rgba8, true, false, 1);
    auto u = g->create_texture(16, 16, 1, gpu::Format::rgba8, true, false, 1);
    CHECK(bool(t) && bool(u));
    CHECK(g->resize(64, 64) == Status::ok);
    gpu::PassDesc pass;
    pass.colors[0] = t.value;
    pass.clear_color = true;
    for (int frame = 0; frame < 2; ++frame) {
        const uint64_t views_before = g->stats().views, dropped_before = g->stats().views_exhausted;
        for (int i = 0; i < 10; ++i) { g->begin_pass(pass); g->end_pass(); }
        CHECK(g->stats().views - views_before == 6);
        CHECK(g->stats().views_exhausted - dropped_before == 4);
        g->copy_texture(u.value, nullptr, t.value, nullptr, false);
        CHECK(g->stats().views_exhausted - dropped_before == 5);
        uint32_t w = 0, h = 0;
        std::vector<std::byte> pixels;
        CHECK(g->read_back(u.value, w, h, pixels) == Status::out_of_memory);
        CHECK(g->present(0) == Status::ok);
    }
    o.view_limit = 0;   // clamped to 3: one pass, then present
    g.reset();
    g = gpu::create_bgfx_gpu(o, error);
    CHECK(g != nullptr);
    if (!g) return;
    auto v = g->create_texture(16, 16, 1, gpu::Format::rgba8, true, false, 1);
    pass.colors[0] = v.value;
    g->begin_pass(pass); g->end_pass();
    g->begin_pass(pass); g->end_pass();
    CHECK(g->stats().views == 1);
    CHECK(g->stats().views_exhausted == 1);
    CHECK(g->resize(64, 64) == Status::ok);
    CHECK(g->present(0) == Status::ok);
}

// The compiled-shader cache: one pack file per folder, appended when a shader is new, read whole by the next user of the folder.
static void test_shader_cache_pack() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "nue_bgfx_tests_cache";
    std::error_code ec;
    fs::remove_all(dir, ec);
    d3d9::FfPixelKey key;
    key.stage_count = 1;
    key.stage[0].color_op = 3;   // SELECTARG1 of the diffuse colour
    shader::TranslateResult translated;
    CHECK(shader::translate_to_spirv(d3d9::build_ff_pixel(key), shader::TranslateOptions{}, translated));
    gpu::ContainerResult first, second, third;
    CHECK(gpu::build_container(translated, gpu::ShaderTarget::spirv, first, dir.string()) && !first.from_cache && !first.bytes.empty());
    CHECK(gpu::build_container(translated, gpu::ShaderTarget::spirv, second, dir.string()) && second.from_cache && second.bytes == first.bytes);
    CHECK(fs::exists(dir / "shaders.nsp") && fs::file_size(dir / "shaders.nsp") == 4 + 16 + first.bytes.size());
    // another spelling of the folder is another pack object: it reads the file written above
    CHECK(gpu::build_container(translated, gpu::ShaderTarget::spirv, third, (dir / ".").string()) && third.from_cache && third.bytes == first.bytes);
    fs::remove_all(dir, ec);
}

// The frame plan (pass_plan.hpp): depth attached to the depth-less views of a run, depth discarded where nothing reads it afterwards.
static void test_pass_plan() {
    using gpu::ViewUse;
    auto pass = [](uint16_t color, uint16_t depth, bool clear_depth = false, bool uses_depth = true) {
        ViewUse v; v.pass = true; v.color = color; v.depth = depth; v.clear_depth = v.clear_stencil = clear_depth; v.stencil_format = true;
        v.draws_use_depth = depth != ViewUse::none && uses_depth; return v;
    };
    auto copy = [](uint16_t to, uint16_t from) { ViewUse v; v.color = to; v.source = from; return v; };
    const uint16_t bb = 1, rt = 2, rt2 = 3, depth = 10, small_depth = 11, none = ViewUse::none;
    // the shape of the game's frame: clear of the back buffer, a reflection target, the scene, a copy, effects, then the last draws on the scene
    const std::vector<ViewUse> frame = {pass(bb, depth, true), pass(rt, small_depth, true), pass(bb, none), pass(bb, depth), copy(rt2, bb), pass(bb, none), pass(bb, depth)};
    gpu::DepthHistory history;
    gpu::FramePlan plan = gpu::plan_frame(frame, history, 30);
    CHECK(plan.depth[2] == depth && plan.depth[5] == depth && plan.attached == 2);   // the depth-less views next to the scene's get its depth
    CHECK(plan.depth[0] == depth && plan.depth[1] == small_depth && plan.depth[4] == none);
    CHECK(plan.discarded == 0);   // the scene's depth is loaded again later in the frame; at the frame's end the history is too short
    for (int f = 0; f < 30; ++f) plan = gpu::plan_frame(frame, history, 30);
    CHECK(plan.discard[6] && plan.discard[1] && !plan.discard[0] && !plan.discard[3] && plan.discarded == 2);   // the last uses, once the game always clears first
    CHECK(!plan.loaded_after_discard);
    // a frame that loads the depth at its first use: no discard of it again
    std::vector<ViewUse> loads = frame;
    loads[0].clear_depth = loads[0].clear_stencil = false;
    plan = gpu::plan_frame(loads, history, 30);
    CHECK(plan.loaded_after_discard);
    for (int f = 0; f < 40; ++f) plan = gpu::plan_frame(frame, history, 30);
    CHECK(!plan.discard[6] && plan.discard[1]);
    // in the middle of a frame: the next view on that depth clears it
    plan = gpu::plan_frame({pass(rt, depth), pass(rt2, depth, true)}, history, 30);
    CHECK(plan.discard[0] && !plan.discard[1]);
    // a depth-less view whose draws use depth (cannot happen through the layer) or two depths in one run: nothing attached
    plan = gpu::plan_frame({pass(bb, depth), pass(bb, none, false, false)}, history, 30);
    CHECK(plan.attached == 1);
    ViewUse odd = pass(bb, none); odd.draws_use_depth = true;
    plan = gpu::plan_frame({pass(bb, depth), odd}, history, 30);
    CHECK(plan.attached == 0);
    plan = gpu::plan_frame({pass(bb, depth), pass(bb, none), pass(bb, small_depth)}, history, 30);
    CHECK(plan.attached == 0);
    // depth bound but not used (the HUD over the scene keeps the scene's depth): taken away, and the depth's last real use is the scene's pass
    gpu::DepthHistory fresh;
    const std::vector<ViewUse> hud = {pass(bb, depth, true), copy(rt2, bb), pass(bb, none), pass(bb, depth, false, false)};
    for (int f = 0; f < 31; ++f) plan = gpu::plan_frame(hud, fresh, 30);
    CHECK(plan.depth[3] == none && plan.detached == 1 && plan.attached == 0);
    CHECK(plan.discard[0]);   // nothing uses the depth after the scene's pass any more
    // a view that clears its depth keeps it even without draws that use it
    plan = gpu::plan_frame({pass(bb, depth, true, false)}, fresh, 30);
    CHECK(plan.depth[0] == depth && plan.detached == 0);
}

// The rename of a copy there and back (the game's glows): A copied to B, draws on B, B blitted back to A.
static void test_rename_plan() {
    using gpu::ViewUse;
    const uint16_t a = 5, b = 6, scene_depth = 20, other = 9, none = ViewUse::none;
    auto make = [&](bool y_samples_a, bool later_reads_b) {
        std::vector<ViewUse> v(4);
        v[0].pass = true; v[0].color = b; v[0].draws = 1; v[0].copy_source = a; v[0].samples = {a}; v[0].clear_color = true;   // the copy
        v[1].pass = true; v[1].color = b; v[1].depth = scene_depth; v[1].draws = 28; v[1].draws_use_depth = true; v[1].samples = {75};   // glows
        if (y_samples_a) v[1].samples.push_back(a);
        v[2].blit = true; v[2].blit_full = true; v[2].color = a; v[2].source = b; v[2].samples = {b};   // StretchRect B -> A
        v[3].pass = true; v[3].color = other; v[3].draws = 1; v[3].samples = {a}; v[3].clear_color = true;
        if (later_reads_b) v[3].samples.push_back(b);
        return v;
    };
    gpu::RenameHistory history;
    std::vector<ViewUse> v = make(false, false);
    gpu::RenamePlan plan = gpu::plan_renames(v, history, 30);
    CHECK(plan.renamed == 0);   // not before 30 frames
    for (int f = 0; f < 30; ++f) { v = make(false, false); plan = gpu::plan_renames(v, history, 30); }
    CHECK(plan.renamed == 1 && plan.silenced.size() == 1 && plan.silenced[0] == 0 && plan.dropped.size() == 1 && plan.dropped[0] == 2);
    CHECK(plan.retarget.size() == 1 && plan.retarget[0].first == 1 && plan.retarget[0].second == a && v[1].color == a && !v[0].pass);
    gpu::RenameHistory h2;
    for (int f = 0; f < 31; ++f) { v = make(true, false); plan = gpu::plan_renames(v, h2, 30); }
    CHECK(plan.renamed == 0);   // the glows read A: not renamed
    gpu::RenameHistory h3;
    for (int f = 0; f < 31; ++f) { v = make(false, true); plan = gpu::plan_renames(v, h3, 30); }
    CHECK(plan.renamed == 0);   // B is read after the blit
    // a frame whose structure around the copy differs (here the last view does not read A): not renamed in that frame
    gpu::RenameHistory h4;
    for (int f = 0; f < 31; ++f) { v = make(false, false); plan = gpu::plan_renames(v, h4, 30); }
    CHECK(plan.renamed == 1);
    v = make(false, false); v.pop_back();
    plan = gpu::plan_renames(v, h4, 30);
    CHECK(plan.renamed == 0);
    // a frame that reads B before writing it, after renamed frames: banned, counted
    v = make(false, false);
    std::vector<ViewUse> reads_first = v;
    ViewUse reader; reader.pass = true; reader.color = other; reader.draws = 1; reader.samples = {b};
    reads_first.insert(reads_first.begin(), reader);
    plan = gpu::plan_renames(reads_first, history, 30);
    CHECK(plan.read_after_rename && plan.failures == 1);
    for (int f = 0; f < 40; ++f) { v = make(false, false); plan = gpu::plan_renames(v, history, 30); }
    CHECK(plan.renamed == 0);
    (void)none;
}

int main() {
    test_pass_plan();
    test_rename_plan();
    test_shader_cache_pack();
    test_external_init_leaves_bgfx_alive();
    test_own_init_still_works();
    test_view_limit();
    if (failures) { std::printf("%d check(s) failed\n", failures); return 1; }
    std::printf("PASS nue_bgfx_tests\n");
    return 0;
}
