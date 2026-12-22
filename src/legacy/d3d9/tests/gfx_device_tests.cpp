// The Direct3D 9 layer on a MANAGED nue_gfx context (include/nue_legacy/d3d9_gfx.hpp), on bgfx's Noop renderer: no window, no GPU. Frames go through
// nue_gfx_present; a resize reaches the layer through nue_gfx; a suspended context is a lost device; a device re-created by nue_gfx (what an Android
// surface change does) makes the layer re-create its GPU objects, with the texture contents restored from the layer's copies.
#include "nue_legacy/d3d9_gfx.hpp"
#include "nue/core.h"
#include "nue/d3d9_layer.hpp"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

using namespace nue;
using namespace nue::d3d9;

namespace {
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } }

constexpr uint32_t kFmtA8R8G8B8 = 21, kFmtX8R8G8B8 = 22, kFmtD24S8 = 75, kPoolManaged = 1, kFvfXyzrhwDiffuse = 0x044, kTriangleList = 4, kClearTarget = 1;

void draw_frame(Device& d, TextureId texture) {
    d.begin_scene();
    const int32_t none[1] = {0};
    d.clear({none, 0}, kClearTarget, 0xFF204080u, 1.0f, 0);
    d.set_fvf(kFvfXyzrhwDiffuse);
    d.set_texture(0, texture);
    struct V { float x, y, z, rhw; uint32_t color; } v[3] = {{10, 10, 0, 1, 0xFFFF0000u}, {200, 10, 0, 1, 0xFF00FF00u}, {10, 200, 0, 1, 0xFF0000FFu}};
    d.draw_up(kTriangleList, 1, {reinterpret_cast<const std::byte*>(v), sizeof v}, sizeof(V));
    d.end_scene();
}
struct HookSeen { int calls = 0; bool draw = true; PresentSource last; GfxDevice* device = nullptr; uint64_t snapshot_presents = 0, stats_resets = ~0ull; };
// reads the device's statistics from inside the hook, as a launcher's log does (in worker mode on the worker thread: stats() must not wait on itself)
bool test_hook(const PresentSource& s, void* user) {
    auto* h = static_cast<HookSeen*>(user); ++h->calls; h->last = s;
    if (h->device) { h->snapshot_presents = h->device->last_frame_stats().presents_by_hook; h->stats_resets = h->device->stats().device_resets; }
    return h->draw;
}
}  // namespace

// The game's glows: A copied exactly to B (a full-target quad, tex t0 * c0 = 1), draws on B, StretchRect B back to A, every frame. After 30 such
// frames the adapter's plan draws on A directly and drops the copy and the blit (BgfxStats::renamed_copies): checked on bgfx's Noop renderer (the
// views and frame buffers are set as on a GPU; nothing is drawn).
static void rename_glows(nue_gfx gfx) {
    std::string error;
    auto dev = create_gfx_device(gfx, LayerOptions{}, error);
    check(dev != nullptr, ("create_gfx_device: " + error).c_str());
    if (!dev) return;
    Device& d = dev->device();
    DeviceParams params;
    params.back_width = 64; params.back_height = 64; params.back_format = kFmtA8R8G8B8; params.depth_format = kFmtD24S8;
    check(d.reset(params) == Status::ok, "reset");
    const uint32_t vs_tokens[] = {0xFFFE0101u, 0x0000001Fu, 0x80000000u, 0x900F0000u, 0x0000001Fu, 0x80000005u, 0x900F0001u,
                                  0x00000001u, 0xC00F0000u, 0x90E40000u, 0x00000001u, 0xE0030000u, 0x90E40001u, 0x0000FFFFu};
    const uint32_t ps_tokens[] = {0xFFFF0101u, 0x00000042u, 0xB00F0000u, 0x00000005u, 0x800F0000u, 0xB0E40000u, 0xA0E40000u, 0x0000FFFFu};
    auto vs = d.create_vertex_shader(vs_tokens);
    auto ps = d.create_pixel_shader(ps_tokens);
    const uint8_t elements[] = {0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 12, 0, 1, 0, 5, 0, 0xFF, 0, 0, 0, 17, 0, 0, 0};
    auto decl = d.create_vertex_declaration(elements);
    auto a = d.create_texture(64, 64, 1, 1 /* render target */, kFmtA8R8G8B8, 0);
    auto b = d.create_texture(64, 64, 1, 1, kFmtA8R8G8B8, 0);
    check(bool(vs) && bool(ps) && bool(decl) && bool(a) && bool(b), "the glows' objects");
    if (!vs || !ps || !decl || !a || !b) return;
    const SurfaceId sa = d.texture_surface(a.value, 0, 0).value, sb = d.texture_surface(b.value, 0, 0).value;
    const SurfaceId back = d.back_buffer(0, 0).value;
    for (int frame = 0; frame < 34; ++frame) {
        d.begin_scene();
        d.set_depth_stencil({});      // the game's effect passes have no depth buffer
        d.set_render_target(0, sa);   // A gets something
        const int32_t none[1] = {0};
        d.clear({none, 0}, kClearTarget, 0xFF102030u, 1.0f, 0);
        d.set_render_target(0, sb);   // the copy A -> B
        d.set_vertex_shader(vs.value); d.set_pixel_shader(ps.value); d.set_vertex_declaration(decl.value);
        d.set_render_state(22, 1);
        d.set_texture(0, a.value);
        d.set_sampler_state(0, 5, 2); d.set_sampler_state(0, 6, 2); d.set_sampler_state(0, 7, 0);
        const Float4 one[1] = {{1, 1, 1, 1}};
        d.set_pixel_shader_constants_f(0, one);
        const float h = 0.5f / 64.0f;
        const float quad[4][5] = {{-1, 1, 0.5f, h, h}, {1, 1, 0.5f, 1 + h, h}, {1, -1, 0.5f, 1 + h, 1 + h}, {-1, -1, 0.5f, h, 1 + h}};
        d.draw_up(6, 2, {reinterpret_cast<const std::byte*>(quad), sizeof quad}, 20);
        d.set_texture(0, {});   // a glow on B, with the scene's depth as the game's glows have it (its own pass)
        d.set_depth_stencil(d.auto_depth_stencil());
        d.set_vertex_shader({}); d.set_pixel_shader({});
        d.set_fvf(kFvfXyzrhwDiffuse);
        struct V { float x, y, z, rhw; uint32_t color; } glow[3] = {{4, 4, 0, 1, 0xFFFFFFFFu}, {30, 4, 0, 1, 0xFFFFFFFFu}, {4, 30, 0, 1, 0xFFFFFFFFu}};
        d.draw_up(kTriangleList, 1, {reinterpret_cast<const std::byte*>(glow), sizeof glow}, sizeof(V));
        check(d.stretch_rect(sb, nullptr, sa, nullptr, 0) == Status::ok, "StretchRect B -> A");
        d.set_depth_stencil({});
        d.set_render_target(0, back);   // A is read by the frame's last draw
        d.set_texture(0, a.value);
        d.draw_up(kTriangleList, 1, {reinterpret_cast<const std::byte*>(glow), sizeof glow}, sizeof(V));
        d.end_scene();
        check(d.present() == Status::ok, "present of a glows frame");
    }
    check(dev->stats().renamed_copies >= 1, "the copy there and back is renamed after 30 frames");
    d.destroy(a.value); d.destroy(b.value);
}

// One device on a MANAGED Noop context, on the calling thread or (worker) on its own worker thread.
static void exercise(nue_gfx gfx, bool worker) {
    std::string error;
    GfxDeviceOptions options;
    options.worker_thread = worker;
    auto dev = create_gfx_device(gfx, LayerOptions{}, options, error);
    check(dev != nullptr, ("create_gfx_device: " + error).c_str());
    if (dev) check(dev->worker_thread() == worker, "worker mode as asked");
    // worker mode: the recorded calls run later; stats() waits until the worker has run everything (and the layer's counters are then current)
    auto drain = [&] { (void)dev->stats(); };
    if (dev) {
        Device& d = dev->device();
        DeviceParams params;
        params.back_width = 640; params.back_height = 480; params.back_format = kFmtX8R8G8B8; params.depth_format = kFmtD24S8;
        check(d.reset(params) == Status::ok, "reset (CreateDevice)");
        check(d.test_cooperative_level() == Status::ok, "a new device is usable");

        // a managed texture with known texels
        auto tex = d.create_texture(4, 4, 1, 0, kFmtA8R8G8B8, kPoolManaged);
        check(bool(tex), "create_texture");
        auto locked = d.lock_texture(tex.value, 0, 0, nullptr, 0);
        check(bool(locked) && locked.value.data, "lock_texture");
        if (locked) for (uint32_t y = 0; y < 4; ++y) for (uint32_t x = 0; x < 4; ++x) { const uint32_t c = 0xFF000000u | (y << 8) | x; std::memcpy(locked.value.data + y * locked.value.pitch + x * 4, &c, 4); }
        check(d.unlock_texture(tex.value, 0, 0) == Status::ok, "unlock_texture");

        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present through nue_gfx_present");
        drain();
        const uint64_t draws = dev->layer().stats().draws;
        check(draws >= 1, "the layer drew");

        // the window size comes from nue_gfx (the layer only moves its letterbox)
        check(nue_gfx_resize(gfx, 800, 600) == NUE_OK, "nue_gfx_resize");
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present after a resize");

        // a present hook (an upscaler) gets the back buffer and the letterbox rectangle; false = the layer blits it itself
        HookSeen seen;
        seen.device = dev.get();
        dev->set_present_hook(&test_hook, &seen);
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present with a hook");
        drain();
        check(seen.calls == 1 && dev->stats().presents_by_hook == 1, "the present hook draws the frame");
        check(seen.stats_resets == dev->stats().device_resets && seen.snapshot_presents == 0, "stats() and last_frame_stats() from inside the hook (no wait on itself)");
        check(dev->last_frame_stats().presents_by_hook == 1, "last_frame_stats: as of the last Present");
        check(seen.last.texture_idx != 0xFFFF && seen.last.width == 640 && seen.last.height == 480 && seen.last.samples == 1, "the hook gets the back buffer");
        check(seen.last.x == 0 && seen.last.y == 0 && seen.last.w == 800 && seen.last.h == 600 && seen.last.window_width == 800 && seen.last.window_height == 600,
              "the hook gets the letterbox rectangle in the window");
        seen.draw = false;
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present with a declining hook");
        drain();
        check(seen.calls == 2 && dev->stats().presents_by_hook == 1, "a hook that declines: the layer's own blit");
        dev->set_present_hook(nullptr, nullptr);
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present without a hook");
        drain();
        check(seen.calls == 2, "no hook: not called");

        // transient buffers: draw_up takes from the transient vertex buffer; the peak follows the frames and starts again after a reset
        const GfxDeviceStats ts = dev->stats();
        check(ts.transient_vb_frame > 0 && ts.transient_vb_peak >= ts.transient_vb_frame && ts.transient_vb_failures == 0 && ts.transient_ib_failures == 0,
              "the transient vertex bytes of a frame are counted");
        dev->reset_transient_peaks();
        check(dev->stats().transient_vb_peak == 0, "reset_transient_peaks");
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present after reset_transient_peaks");
        drain();
        check(dev->stats().transient_vb_peak == dev->stats().transient_vb_frame, "the peak starts again from the next frame");

        // suspended (Android: the surface is gone): a lost device, nothing is drawn
        check(nue_gfx_suspend(gfx) == NUE_OK, "nue_gfx_suspend");
        if (worker) {   // the worker applies the suspension at its next frame; Present answers with the last frame it finished
            draw_frame(d, tex.value);
            d.present();
            check(d.present() == Status::device_lost, "worker: a Present after the suspension reports D3DERR_DEVICELOST");
        }
        check(d.test_cooperative_level() == Status::device_lost, "suspended: D3DERR_DEVICELOST");
        drain();
        const uint64_t before = dev->layer().stats().draws, lost_presents = dev->stats().lost_presents;
        draw_frame(d, tex.value);
        drain();
        check(dev->layer().stats().draws == before && dev->stats().lost_draws >= 2, "draws and clears of a lost device do nothing");
        if (!worker) check(d.present() == Status::device_lost && dev->stats().lost_presents == lost_presents + 1, "present of a lost device fails");
        else { d.present(); check(d.present() == Status::device_lost && dev->stats().lost_presents == lost_presents + 2, "present of a lost device fails"); }
        check(d.reset(params) == Status::device_lost, "reset fails while suspended");
        check(nue_gfx_resume(gfx) == NUE_OK, "nue_gfx_resume");
        check(d.test_cooperative_level() == Status::ok, "resumed with the same surface: usable again, no reset needed");
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present after resume");
        if (worker) {   // nue_gfx_reset_device belongs to the render thread, which is the worker's: a reported loss below covers the re-creation
            if (nue_gfx_report_device_lost(gfx) == NUE_OK) {
                draw_frame(d, tex.value);
                d.present();
                check(d.present() == Status::device_lost, "worker: a reported loss shows at the next Present");
                check(d.test_cooperative_level() == Status::device_not_reset, "reported loss: D3DERR_DEVICENOTRESET");
                check(d.reset(params) == Status::ok && dev->stats().device_resets == 1, "Reset re-creates the device and the layer's objects on the worker");
                check(d.test_cooperative_level() == Status::ok, "usable after Reset");
                draw_frame(d, tex.value);
                check(d.present() == Status::ok, "present after a reported loss and Reset");
                drain();
                check(dev->layer().stats().gpu_resets == 1 && dev->layer().stats().levels_restored >= 1, "the texture was uploaded again from its copy");
                auto again = d.lock_texture(tex.value, 0, 0, nullptr, 0x10 /* read only */);
                uint32_t texel = 0;
                if (again) std::memcpy(&texel, again.value.data + 2 * again.value.pitch + 3 * 4, 4);
                check(bool(again) && texel == (0xFF000000u | (2u << 8) | 3u), "the texture keeps its texels across the device reset");
                d.unlock_texture(tex.value, 0, 0);
            }
            d.destroy(tex.value);
            dev.reset();
            return;
        }

        // nue_gfx re-creates its device (a new surface on Android, a removed GPU): every bgfx object is gone
        const uint32_t generation = dev->stats().generation;
        check(nue_gfx_reset_device(gfx, NUE_TRUE) == NUE_OK, "nue_gfx_reset_device (forced)");
        check(d.test_cooperative_level() == Status::device_not_reset, "a re-created device: D3DERR_DEVICENOTRESET");
        check(dev->stats().generation == generation + 1 && dev->stats().device_resets == 1, "the layer follows the new generation");
        check(dev->layer().stats().gpu_resets == 1 && dev->layer().stats().levels_restored >= 1, "the texture was uploaded again from its copy");
        check(d.reset(params) == Status::ok, "the game's Reset");
        check(d.test_cooperative_level() == Status::ok, "usable after Reset");
        draw_frame(d, tex.value);
        check(d.present() == Status::ok, "present on the new device");
        check(dev->layer().stats().draws > before, "drawing again on the new device");
        auto again = d.lock_texture(tex.value, 0, 0, nullptr, 0x10 /* read only */);
        uint32_t texel = 0;
        if (again) std::memcpy(&texel, again.value.data + 2 * again.value.pitch + 3 * 4, 4);
        check(bool(again) && texel == (0xFF000000u | (2u << 8) | 3u), "the texture keeps its texels across the device reset");
        d.unlock_texture(tex.value, 0, 0);

        // a device loss the renderer reports: NEEDS_RESET, and Reset re-creates the device through nue_gfx_reset_device
        if (nue_gfx_report_device_lost(gfx) == NUE_OK && nue_gfx_get_state(gfx) == NUE_GFX_STATE_NEEDS_RESET) {
            check(d.test_cooperative_level() == Status::device_not_reset, "reported loss: D3DERR_DEVICENOTRESET");
            check(d.reset(params) == Status::ok && dev->stats().device_resets == 2, "Reset re-creates the device and the layer's objects");
            draw_frame(d, tex.value);
            check(d.present() == Status::ok, "present after a reported loss and Reset");
        }
        d.destroy(tex.value);
        dev.reset();
    }
}

int main() {
    const std::string root = (std::filesystem::temp_directory_path() / "nue_d3d9_gfx_tests").string();
    std::filesystem::create_directories(root + "/data");
    nue_init_desc init;
    NUE_STRUCT_INIT(&init);
    init.api_version = NUE_API_VERSION;
    init.app_name = "nue_d3d9_gfx_tests"; init.app_id = "nue-d3d9-gfx-tests"; init.org_name = "NUE";
    init.backend = NUE_BACKEND_NULL;
    init.flags = NUE_INIT_HEADLESS | NUE_INIT_NO_CRASH_HANDLER | NUE_INIT_NO_LOG_FILE | NUE_INIT_DETERMINISTIC;
    const std::string data = root + "/data", user = root + "/user";
    init.game_data_path = data.c_str(); init.user_data_path = user.c_str();
    init.log_level = NUE_LOG_WARN;
    if (!NUE_SUCCEEDED(nue_init(&init))) { std::printf("FAIL: nue_init: %s\n", nue_get_last_error_message()); return 1; }

    {
        nue_gfx_desc gd;
        NUE_STRUCT_INIT(&gd);
        gd.renderer = NUE_RENDERER_NOOP;   // MANAGED: nue_gfx initialises bgfx (Noop), no window
        gd.shader_cache_dir = "cache:shaders/d3d9";
        nue_gfx gfx = nullptr;
        check(nue_gfx_create(&gd, &gfx) == NUE_OK && gfx, "nue_gfx_create (MANAGED, Noop)");

        // a PREPARE context is refused: bgfx is not initialised there
        nue_gfx_desc pd = gd;
        pd.flags = NUE_GFX_PREPARE_ONLY;
        pd.shader_cache_dir = nullptr;
        nue_gfx prepare = nullptr;
        if (nue_gfx_create(&pd, &prepare) == NUE_OK) {
            std::string error;
            check(!create_gfx_device(prepare, LayerOptions{}, error) && !error.empty(), "a PREPARE context is refused");
            nue_gfx_destroy(prepare);
        }

        exercise(gfx, false);
        rename_glows(gfx);
        nue_gfx_destroy(gfx);
    }
    {   // the same on a worker thread: the worker takes the render thread while the device lives
        nue_gfx_desc gd;
        NUE_STRUCT_INIT(&gd);
        gd.renderer = NUE_RENDERER_NOOP;
        gd.shader_cache_dir = "cache:shaders/d3d9";
        nue_gfx gfx = nullptr;
        check(nue_gfx_create(&gd, &gfx) == NUE_OK && gfx, "nue_gfx_create (MANAGED, Noop) for the worker");
        if (gfx) {
            exercise(gfx, true);
            uint32_t frame = 0;
            check(nue_gfx_present(gfx, &frame) == NUE_OK, "the creating thread is the render thread again after the device is destroyed");
            nue_gfx_destroy(gfx);
        }
    }
    nue_shutdown();
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("PASS the Direct3D 9 layer on nue_gfx (Noop), on the calling thread and on a worker: frames, resize, suspend, device re-creation\n");
    return 0;
}
