// OPTIONAL local test (-DNUE_GFX_LOCAL_TESTS=ON, Windows, needs a GPU; never run in CI): the real renderers (Direct3D 11 required; Vulkan, Direct3D 12, OpenGL when the machine has them) on a HIDDEN window.
// The window is created with NUE_WINDOW_HIDDEN, is never shown and never fullscreen; frames are read back with nue_gfx_request_capture and checked pixel by pixel.
// Covers: renderer choice, GPU caps from the live renderer, clear + draw + present, capture, resize, suspend/resume, device reset and the texture budget.
#include "nue_test.h"
#include "test_env.h"

#include "../../../samples/hello_gfx/draw.hpp"

#include <bgfx/nue_native.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>

namespace {

struct Capture {
    bool got = false;
    int w = 0, h = 0, pitch = 0;
    std::vector<uint8_t> px;
};

void NUE_CALL on_capture(void* ud, int32_t w, int32_t h, int32_t pitch, const void* bgra) {
    Capture* c = static_cast<Capture*>(ud);
    c->w = w; c->h = h; c->pitch = pitch;
    c->px.assign(static_cast<const uint8_t*>(bgra), static_cast<const uint8_t*>(bgra) + size_t(pitch) * h);
    c->got = true;
}

struct Rgb { int r, g, b; };
Rgb at(const Capture& c, int x, int y) {
    const uint8_t* p = c.px.data() + size_t(y) * c.pitch + size_t(x) * 4;   // BGRA
    return {p[2], p[1], p[0]};
}
bool near(Rgb a, Rgb b, int tol = 3) { return std::abs(a.r - b.r) <= tol && std::abs(a.g - b.g) <= tol && std::abs(a.b - b.b) <= tol; }

// One frame: clear, a red quad in the middle, present. `want_capture` asks for the frame back.
void frame(nue_gfx g, hello_gfx::Pipeline& pipe, Capture* cap) {
    nue_gfx_native nat;
    NUE_STRUCT_INIT(&nat);
    nue_gfx_get_native(g, &nat);
    bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x4080c0ffu, 1.0f, 0);   // RGBA: (0x40, 0x80, 0xc0)
    bgfx::setViewRect(0, 0, 0, uint16_t(nat.pixel_width), uint16_t(nat.pixel_height));
    hello_gfx::Pipeline::set_view_2d(0, nat.pixel_width, nat.pixel_height);
    bgfx::touch(0);
    const float w = float(nat.pixel_width), h = float(nat.pixel_height);
    pipe.quad(0, w * 0.25f, h * 0.25f, w * 0.5f, h * 0.5f, 0xff0000ffu /* abgr: red */, pipe.white);
    if (cap) { cap->got = false; nue_gfx_request_capture(g, on_capture, cap); }
    uint32_t n = 0;
    nue_gfx_present(g, &n);
}

// Frames until the capture callback has fired (bgfx delivers it a couple of frames later).
bool wait_capture(nue_gfx g, hello_gfx::Pipeline& pipe, Capture& cap) {
    for (int i = 0; i < 10 && !cap.got; ++i) frame(g, pipe, nullptr);
    return cap.got;
}

// The same frame (drawn by `draw`) until its capture has arrived; `stats` gets the render pass counters of one of those frames (Vulkan; zero elsewhere).
template <typename Draw>
bool capture_of(nue_gfx g, const Draw& draw, Capture& cap, bgfx::nue::PassStats* stats) {
    cap.got = false;
    for (int i = 0; i < 16 && !cap.got; ++i) {
        draw();
        if (i == 2) nue_gfx_request_capture(g, on_capture, &cap);
        uint32_t n = 0;
        nue_gfx_present(g, &n);
        if (i >= 3) bgfx::nue::getPassStats(stats);                           // the last frame the renderer finished: one of these
    }
    return cap.got;
}

// Pixel coordinates like Pipeline::set_view_2d, with everything of the view at one depth.
void set_view_2d_at(bgfx::ViewId view, int w, int h, float depth) {
    const float proj[16] = {2.0f / float(w), 0, 0, 0, 0, -2.0f / float(h), 0, 0, 0, 0, 1, 0, -1, 1, depth, 1};
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    bgfx::setViewTransform(view, identity, proj);
}

// A quad that tests and writes the depth.
void quad_depth(const hello_gfx::Pipeline& pipe, bgfx::ViewId view, float x, float y, float w, float h, uint32_t abgr) {
    const hello_gfx::Vertex q[6] = {{x, y, 0, 0, abgr}, {x + w, y, 1, 0, abgr}, {x + w, y + h, 1, 1, abgr}, {x, y, 0, 0, abgr}, {x + w, y + h, 1, 1, abgr}, {x, y + h, 0, 1, abgr}};
    if (bgfx::getAvailTransientVertexBuffer(6, pipe.layout) < 6) return;
    bgfx::TransientVertexBuffer tvb;
    bgfx::allocTransientVertexBuffer(&tvb, 6, pipe.layout);
    std::memcpy(tvb.data, q, sizeof q);
    bgfx::setVertexBuffer(0, &tvb);
    bgfx::setTexture(0, pipe.sampler, pipe.white);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
    bgfx::submit(view, pipe.program);
}

// The statistics lines of the gfx log (gfx.stats_interval, gfx.pass_times): the first of each kind per renderer is printed, all are counted.
struct StatLines { int timing = 0, passes = 0, swap_chain = 0, images = 0, pass_times = 0, pass_rows = 0; };
StatLines g_lines;

void NUE_CALL on_log(void*, const nue_log_record* rec) {
    if (!rec || !rec->tag || !rec->message || std::strcmp(rec->tag, "gfx") != 0) return;
    const char* m = rec->message;
    int* count = std::strstr(m, "frame stats") ? &g_lines.timing : std::strstr(m, "render passes per frame") ? &g_lines.passes : std::strstr(m, "swap chains created") ? &g_lines.swap_chain
               : std::strstr(m, "images created") ? &g_lines.images : std::strstr(m, "GPU time per render pass") ? &g_lines.pass_times : std::strncmp(m, "  pass ", 7) == 0 ? &g_lines.pass_rows : nullptr;
    if (!count) return;
    if ((*count)++ == 0 || (count == &g_lines.pass_rows && *count <= 3)) std::printf("  [gfx] %s\n", m);
}

}  // namespace

static std::string g_root;
static bool start_engine() {
    const std::string root = nue_test::unique_temp_dir("gfx_local");
    g_root = root;
    nue_init_desc d;
    NUE_STRUCT_INIT(&d);
    d.api_version = NUE_API_VERSION;
    d.app_name = "NUE gfx local test"; d.app_id = "nue-gfx-local"; d.org_name = "NUE";
    d.backend = NUE_BACKEND_SDL3;
    d.flags = NUE_INIT_NO_CRASH_HANDLER | NUE_INIT_NO_LOG_FILE;                 // NOT headless: the window needs a real HWND
    d.game_data_path = root.c_str();
    const std::string user = root + "/user";
    d.user_data_path = user.c_str();
    d.log_level = NUE_LOG_INFO;
    static std::string user_keep;
    user_keep = user;
    d.user_data_path = user_keep.c_str();
    static std::string root_keep;
    root_keep = root;
    d.game_data_path = root_keep.c_str();
    if (NUE_FAILED(nue_init(&d))) return false;
    nue_log_sink_desc sink;
    NUE_STRUCT_INIT(&sink);
    sink.kind = NUE_LOG_SINK_CALLBACK;
    sink.min_level = NUE_LOG_INFO;
    sink.callback = on_log;
    nue_log_sink_id id = 0;
    return NUE_SUCCEEDED(nue_log_add_sink(&sink, &id));
}

// One renderer, one hidden window, the whole sequence. `required` = a failure to create it is a test failure (otherwise it is reported and skipped).
static void run_on(nue_renderer rend, bool required) {
    nue_window_desc wd;
    NUE_STRUCT_INIT(&wd);
    wd.title = "nue gfx hidden test";
    wd.width = 320; wd.height = 240;
    wd.flags = NUE_WINDOW_HIDDEN | NUE_WINDOW_RESIZABLE;                           // hidden: nothing appears on the desktop
    nue_window w = nullptr;
    CHECK(NUE_SUCCEEDED(nue_window_create(&wd, &w)));
    CHECK(!nue_window_is_visible(w));
    CHECK_EQ(nue_window_get_mode(w), NUE_WINDOW_MODE_WINDOWED);

    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.window = w;
    gd.renderer = rend;                                                       // strict: no fallback
    gd.flags = NUE_GFX_CAPTURE | NUE_GFX_DEBUG;
    gd.shader_cache_dir = "cache:shaders";
    nue_gfx g = nullptr;
    nue_result r = nue_gfx_create(&gd, &g);
    if (NUE_FAILED(r)) { std::printf("  nue_gfx_create failed: %s\n", nue_get_last_error_message()); }
    if (!g) { std::printf("  %s: not available here (skipped)\n", nue_renderer_name(rend)); nue_window_destroy(w); if (required) CHECK(NUE_SUCCEEDED(r)); return; }
    CHECK_EQ(nue_gfx_get_renderer(g), rend);
    CHECK(!nue_window_is_visible(w));
    g_lines = StatLines();

    // live capabilities
    nue_gfx_caps caps;
    NUE_STRUCT_INIT(&caps);
    CHECK(NUE_SUCCEEDED(nue_gfx_get_caps(g, &caps)));
    std::printf("  renderer '%s', adapter '%s', vendor 0x%04x, max texture %u\n", caps.renderer_name, caps.adapter_name, caps.vendor_id, caps.max_texture_size);
    CHECK(std::string(caps.renderer_name).find(nue_renderer_name(rend)) != std::string::npos);
    CHECK(caps.max_texture_size >= 4096);
    nue_gpu_caps gc;
    NUE_STRUCT_INIT(&gc);
    CHECK_EQ(nue_gfx_get_gpu_caps(g, &gc), NUE_OK);
    CHECK(gc.probed);
    CHECK_EQ(gc.renderer, rend);
    CHECK(gc.format[NUE_FMT_RGBA8] & NUE_FMTSUP_RENDER_TARGET);
    CHECK(gc.format[NUE_FMT_BC1] & NUE_FMTSUP_SAMPLE);                             // every desktop GPU samples BCn
    CHECK(!(gc.format[NUE_FMT_BC1] & NUE_FMTSUP_EMULATED));
    std::printf("  BC1 %s, BC7 %s, ASTC %s, ETC2 %s, max texture %u, msaa %u\n", (gc.format[NUE_FMT_BC1] & NUE_FMTSUP_SAMPLE) ? "yes" : "no",
                (gc.format[NUE_FMT_BC7] & NUE_FMTSUP_SAMPLE) ? "yes" : "no", (gc.format[NUE_FMT_ASTC_LDR] & NUE_FMTSUP_SAMPLE) ? "yes" : "no",
                (gc.format[NUE_FMT_ETC2_RGB] & NUE_FMTSUP_SAMPLE) ? "yes" : "no", gc.max_texture_2d, gc.max_msaa_samples);
    nue_tex_caps tc;
    NUE_STRUCT_INIT(&tc);
    CHECK(NUE_SUCCEEDED(nue_gfx_get_tex_caps(g, &tc)));
    CHECK(nue_tex_caps_can_use(&tc, NUE_TEX_BC1_UNORM));

    // memory: the texture budget sees the resources
    CHECK_EQ(nue_gfx_memory_request(g, 4 + 8 * 8 * 4), NUE_OK);
    hello_gfx::Pipeline pipe;
    CHECK(pipe.init());

    // clear + draw + capture
    Capture cap;
    frame(g, pipe, nullptr);
    frame(g, pipe, &cap);
    CHECK(wait_capture(g, pipe, cap));
    CHECK_EQ(cap.w, 320);
    CHECK_EQ(cap.h, 240);
    if (cap.got && cap.w == 320 && cap.h == 240) {
        CHECK(near(at(cap, 4, 4), {0x40, 0x80, 0xc0}));                            // clear colour in the corner
        CHECK(near(at(cap, 160, 120), {0xff, 0x00, 0x00}));                        // red quad in the middle
        CHECK(near(at(cap, 316, 236), {0x40, 0x80, 0xc0}));
    }

    // The passes on the window itself (what a tile based GPU pays for; bgfx patch, counted on Vulkan). A present without a clear: two views that cover the window
    // are one pass that loads nothing (the swap chain image has no picture to load) and writes no depth back.
    {
        nue_gfx_native nat;
        NUE_STRUCT_INIT(&nat);
        nue_gfx_get_native(g, &nat);
        const int W = nat.pixel_width, H = nat.pixel_height;
        const auto no_clear = [&] {
            for (bgfx::ViewId v = 0; v < 2; ++v) {
                bgfx::setViewFrameBuffer(v, BGFX_INVALID_HANDLE);
                bgfx::setViewClear(v, BGFX_CLEAR_NONE);
                bgfx::setViewRect(v, 0, 0, uint16_t(W), uint16_t(H));
                hello_gfx::Pipeline::set_view_2d(v, W, H);
            }
            pipe.quad(0, 0, 0, float(W), float(H), 0xff00ff00u /* green */, pipe.white);
            pipe.quad(1, W * 0.25f, H * 0.25f, W * 0.5f, H * 0.5f, 0xff0000ffu /* red */, pipe.white);
        };
        const bool depth = nue_config_get_bool("gfx.backbuffer_depth", NUE_TRUE) != NUE_FALSE;
        bgfx::nue::PassStats ps = {};
        CHECK(capture_of(g, no_clear, cap, &ps));
        if (cap.got) {
            CHECK(near(at(cap, 4, 4), {0x00, 0xff, 0x00}));
            CHECK(near(at(cap, cap.w / 2, cap.h / 2), {0xff, 0x00, 0x00}));
            CHECK(near(at(cap, cap.w - 4, cap.h - 4), {0x00, 0xff, 0x00}));
        }
        if (rend == NUE_RENDERER_VULKAN) {
            std::printf("  present without a clear: %u pass(es), colour loaded %u cleared %u, depth loaded %u written back %u\n", ps.passes, ps.colorLoaded, ps.colorCleared,
                        ps.depthLoaded, ps.depthStored);
            CHECK_EQ(ps.passes, 1u);
            CHECK_EQ(ps.colorLoaded, 0u);
            CHECK_EQ(ps.colorCleared, 0u);
            CHECK_EQ(ps.depthLoaded, 0u);
            CHECK_EQ(ps.depthStored, 0u);
        }

        // Two passes on the window in one frame with another target in between: the depth of the first is what the second tests against, so it is kept between
        // them (written back by the first, loaded by the second) and only the last pass of the frame drops it.
        const bgfx::FrameBufferHandle other = bgfx::createFrameBuffer(16, 16, bgfx::TextureFormat::RGBA8);
        const auto two_passes = [&] {
            bgfx::setViewFrameBuffer(0, BGFX_INVALID_HANDLE);
            bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000ffu, 1.0f, 0);
            bgfx::setViewRect(0, 0, 0, uint16_t(W), uint16_t(H));
            set_view_2d_at(0, W, H, 0.25f);
            quad_depth(pipe, 0, W * 0.25f, H * 0.25f, W * 0.5f, H * 0.5f, 0xff0000ffu /* red, written at depth 0.25 */);
            bgfx::setViewFrameBuffer(1, other);
            bgfx::setViewClear(1, BGFX_CLEAR_COLOR, 0x112233ffu, 1.0f, 0);
            bgfx::setViewRect(1, 0, 0, 16, 16);
            bgfx::touch(1);
            bgfx::setViewFrameBuffer(2, BGFX_INVALID_HANDLE);
            bgfx::setViewClear(2, BGFX_CLEAR_NONE);
            bgfx::setViewRect(2, 0, 0, uint16_t(W), uint16_t(H));
            set_view_2d_at(2, W, H, 0.5f);
            quad_depth(pipe, 2, 0, 0, float(W), float(H), 0xff00ff00u /* green at depth 0.5: behind the red quad */);
        };
        ps = {};
        CHECK(capture_of(g, two_passes, cap, &ps));
        if (cap.got) {
            CHECK(near(at(cap, 4, 4), {0x00, 0xff, 0x00}));
            CHECK(near(at(cap, cap.w / 2, cap.h / 2), depth ? Rgb{0xff, 0x00, 0x00} : Rgb{0x00, 0xff, 0x00}));   // the red quad of the first pass is in front, when the window has a depth buffer
        }
        if (rend == NUE_RENDERER_VULKAN) {
            std::printf("  two passes on the window: %u passes, colour loaded %u cleared %u, depth loaded %u cleared %u written back %u\n", ps.passes, ps.colorLoaded,
                        ps.colorCleared, ps.depthLoaded, ps.depthCleared, ps.depthStored);
            CHECK_EQ(ps.passes, 3u);
            CHECK_EQ(ps.colorLoaded, 1u);                                          // the second pass on the window
            CHECK_EQ(ps.colorCleared, 2u);
            CHECK_EQ(ps.depthCleared, depth ? 1u : 0u);
            CHECK_EQ(ps.depthLoaded, depth ? 1u : 0u);
            CHECK_EQ(ps.depthStored, depth ? 1u : 0u);                                          // by the first pass only
        }
        for (bgfx::ViewId v = 0; v < 3; ++v) bgfx::setViewFrameBuffer(v, BGFX_INVALID_HANDLE);
        bgfx::destroy(other);
        hello_gfx::Pipeline::set_view_2d(0, W, H);
    }

    // resize: the user drags the border (here: set_size on the hidden window); the window event makes the swap chain follow, applied at once on the render thread.
    // (Vulkan swap chains are bound to the surface size, so the back buffer can only follow the window; an explicit nue_gfx_resize to another size is for D3D/GL.)
    nue_gfx_set_auto_events(g, NUE_TRUE);
    CHECK(NUE_SUCCEEDED(nue_window_set_size(w, 256, 192)));
    for (int i = 0; i < 50; ++i) {
        nue_pump_events();
        nue_gfx_native now;
        NUE_STRUCT_INIT(&now);
        nue_gfx_get_native(g, &now);
        if (now.pixel_width == 256 && now.pixel_height == 192) break;
        nue_sleep_ns(10000000, NUE_SLEEP_COARSE);
    }
    for (int i = 0; i < 6; ++i) frame(g, pipe, nullptr);                          // let the swap chain settle (D3D12 is several frames deep)
    frame(g, pipe, &cap);
    CHECK(wait_capture(g, pipe, cap));
    CHECK_EQ(cap.w, 256);
    CHECK_EQ(cap.h, 192);
    if (cap.got) { const Rgb c = at(cap, cap.w / 2, cap.h / 2); std::printf("  after resize: %dx%d centre %02x%02x%02x\n", cap.w, cap.h, c.r, c.g, c.b); }
    if (cap.got && cap.w == 256 && cap.h == 192) CHECK(near(at(cap, 128, 96), {0xff, 0x00, 0x00}));

    // suspend / resume: nothing is presented while suspended
    CHECK_EQ(nue_gfx_suspend(g), NUE_OK);
    uint32_t n = 0;
    CHECK_EQ(nue_gfx_present(g, &n), NUE_OK_NOOP);
    CHECK_EQ(nue_gfx_resume(g), NUE_OK);
    frame(g, pipe, &cap);
    CHECK(wait_capture(g, pipe, cap));

    // a size change while suspended: a suspended renderer leaves its swap chain alone (on Android the window may be gone), and the change is applied when it resumes
    CHECK_EQ(nue_gfx_suspend(g), NUE_OK);
    CHECK(NUE_SUCCEEDED(nue_window_set_size(w, 300, 200)));
    for (int i = 0; i < 50; ++i) {
        nue_pump_events();
        nue_gfx_native now;
        NUE_STRUCT_INIT(&now);
        nue_gfx_get_native(g, &now);
        if (now.pixel_width == 300 && now.pixel_height == 200) break;
        nue_sleep_ns(10000000, NUE_SLEEP_COARSE);
    }
    for (int i = 0; i < 3; ++i) { n = 0; CHECK_EQ(nue_gfx_present(g, &n), NUE_OK_NOOP); }
    CHECK_EQ(nue_gfx_resume(g), NUE_OK);
    for (int i = 0; i < 6; ++i) frame(g, pipe, nullptr);
    frame(g, pipe, &cap);
    CHECK(wait_capture(g, pipe, cap));
    if (cap.got) { const Rgb c = at(cap, cap.w / 2, cap.h / 2); std::printf("  resized while suspended: %dx%d centre %02x%02x%02x\n", cap.w, cap.h, c.r, c.g, c.b); }
    CHECK_EQ(cap.w, 300);
    CHECK_EQ(cap.h, 200);
    if (cap.got && cap.w == 300 && cap.h == 200) CHECK(near(at(cap, 150, 100), {0xff, 0x00, 0x00}));

    // device reset: GPU objects are gone, the generation moves, drawing works again after recreating them
    nue_gfx_native nat;
    NUE_STRUCT_INIT(&nat);
    nue_gfx_get_native(g, &nat);
    const uint32_t gen = nat.generation;
    pipe.shutdown();
    CHECK_EQ(nue_gfx_reset_device(g, NUE_TRUE), NUE_OK);
    NUE_STRUCT_INIT(&nat);
    nue_gfx_get_native(g, &nat);
    CHECK_EQ(nat.generation, gen + 1);
    CHECK(nat.bgfx_initialized);
    CHECK(pipe.init());
    for (int i = 0; i < 6; ++i) frame(g, pipe, nullptr);
    frame(g, pipe, &cap);
    CHECK(wait_capture(g, pipe, cap));
    if (cap.got) { const Rgb c = at(cap, cap.w / 2, cap.h / 2); std::printf("  after reset: %dx%d centre %02x%02x%02x\n", cap.w, cap.h, c.r, c.g, c.b); }
    if (cap.got) CHECK(near(at(cap, cap.w / 2, cap.h / 2), {0xff, 0x00, 0x00}));

    // the shader / pipeline cache directory exists and nothing leaked into the budget when everything is released
    char dir[512];
    size_t need = 0;
    CHECK_EQ(nue_gfx_get_shader_cache_dir(g, dir, sizeof dir, &need), NUE_OK);
    CHECK(std::filesystem::is_directory(dir));
    pipe.shutdown();
    nue_gfx_memory_report(g, -int64_t(4 + 8 * 8 * 4));
    nue_budget_id id = 0;
    CHECK_EQ(nue_budget_find("texture", &id), NUE_OK);
    nue_budget_state st;
    NUE_STRUCT_INIT(&st);
    nue_budget_get_state(id, &st);
    CHECK_EQ(st.used_bytes, uint64_t(0));

    // the statistics lines were logged: the timing on every renderer; the render passes, the swap chain, the images and the pass times on Vulkan
    CHECK(g_lines.timing > 0);
    if (rend == NUE_RENDERER_VULKAN) {
        CHECK(g_lines.passes > 0);
        CHECK(g_lines.swap_chain > 0);
        CHECK(g_lines.images > 0);
        CHECK(g_lines.pass_times > 0);
        CHECK(g_lines.pass_rows > 0);
    }

    CHECK(!nue_window_is_visible(w));                                              // it never appeared
    nue_gfx_destroy(g);
    nue_window_destroy(w);
}

TEST_CASE(all_renderers_on_hidden_windows) {
    CHECK(start_engine());
    nue_config_set_int("gfx.stats_interval", 16);      // the frame statistics lines of the log (printed by on_log): timing, and on Vulkan the render passes,
    nue_config_set_int("gfx.pass_times", 3);           // the swap chain, the images created and the three most expensive passes
    run_on(NUE_RENDERER_D3D11, true);      // the reference renderer of the engine on Windows
    run_on(NUE_RENDERER_VULKAN, false);
    run_on(NUE_RENDERER_D3D12, false);
    run_on(NUE_RENDERER_OPENGL, false);
    nue_config_set_bool("gfx.backbuffer_depth", NUE_FALSE);    // the same pictures from a window without a depth-stencil buffer
    run_on(NUE_RENDERER_D3D11, true);
    run_on(NUE_RENDERER_VULKAN, false);
    run_on(NUE_RENDERER_D3D12, false);
    nue_shutdown();
    std::error_code ec;
    std::filesystem::remove_all(g_root, ec);
}

TEST_MAIN_BEGIN
    RUN(all_renderers_on_hidden_windows);
TEST_MAIN_END
