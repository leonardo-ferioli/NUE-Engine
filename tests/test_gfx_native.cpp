// nue_gfx native access (0.1.9): NUE_GFX_OFFSCREEN validation, pre-device hooks, extra Vulkan extensions and the native texture / pass entry points. NOOP contexts only:
// no GPU and no window. What a real D3D12 / Vulkan device answers is the gfx module's to test.
#include "test_env.h"
#include "nue_test.h"

#include "../gfx/gfx_internal.h"

#include <thread>
#include <vector>

using nue_test::Engine;

namespace {

int g_hook_calls = 0;
nue_renderer g_hook_renderer = NUE_RENDERER_AUTO;
void NUE_CALL pre_device(void* ud, nue_renderer r) { ++g_hook_calls; g_hook_renderer = r; *static_cast<int*>(ud) += 1; }
void NUE_CALL pass_fn(void*, nue_gfx, const nue_gfx_native_pass*) {}

nue_gfx_desc noop_desc() {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = NUE_RENDERER_NOOP;
    return gd;
}

}  // namespace

TEST_CASE(offscreen_needs_a_size_and_no_window) {
    Engine e;
    nue_gfx g = nullptr;
    nue_gfx_desc gd = noop_desc();
    gd.flags = NUE_GFX_OFFSCREEN;
    CHECK_EQ(nue_gfx_create(&gd, &g), NUE_ERR_INVALID_ARGUMENT);   // no size
    CHECK(g == nullptr);

    gd.width = 640; gd.height = 360;
    CHECK_EQ(nue_gfx_create(&gd, &g), NUE_OK);
    nue_gfx_native nat;
    NUE_STRUCT_INIT(&nat);
    CHECK_EQ(nue_gfx_get_native(g, &nat), NUE_OK);
    CHECK_EQ(nat.pixel_width, 640);
    CHECK_EQ(nat.pixel_height, 360);
    uint32_t frame = 0;
    CHECK_EQ(nue_gfx_present(g, &frame), NUE_OK);
    nue_gfx_destroy(g);

    nue_window_desc wd;
    NUE_STRUCT_INIT(&wd);
    nue_window w = nullptr;
    CHECK_EQ(nue_window_create(&wd, &w), NUE_OK);
    gd.window = w;
    g = nullptr;
    CHECK_EQ(nue_gfx_create(&gd, &g), NUE_ERR_INVALID_ARGUMENT);   // offscreen has no window
    nue_window_destroy(w);

    // a real renderer without a window: allowed with the flag. Without the bgfx module (NUE_WITH_GFX=OFF) it is simply unsupported; with it, a GPU decides.
    gd = noop_desc();
    gd.renderer = NUE_RENDERER_AUTO;
    gd.flags = NUE_GFX_OFFSCREEN;
    gd.width = 64; gd.height = 64;
    g = nullptr;
    const nue_result r = nue_gfx_create(&gd, &g);
    CHECK(r != NUE_ERR_INVALID_ARGUMENT);   // the argument rules above are satisfied
    if (NUE_SUCCEEDED(r)) nue_gfx_destroy(g);
}

TEST_CASE(native_entry_points_refuse_what_they_cannot_do) {
    Engine e;
    nue_gfx g = nullptr;
    nue_gfx_desc gd = noop_desc();
    CHECK_EQ(nue_gfx_create(&gd, &g), NUE_OK);
    nue_gfx_native_texture nt;
    NUE_STRUCT_INIT(&nt);
    CHECK_EQ(nue_gfx_get_native_texture(g, 3, &nt), NUE_ERR_UNSUPPORTED);   // NOOP: no native device
    CHECK_EQ(nue_gfx_get_native_texture(g, 3, nullptr), NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(nue_gfx_schedule_native_pass(g, 10, pass_fn, nullptr), NUE_ERR_UNSUPPORTED);
    CHECK_EQ(nue_gfx_schedule_native_pass(g, 10, nullptr, nullptr), NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(nue_gfx_get_native_texture(nullptr, 3, &nt), NUE_ERR_INVALID_HANDLE);
    CHECK_EQ(nue_gfx_schedule_native_pass(nullptr, 10, pass_fn, nullptr), NUE_ERR_INVALID_HANDLE);
    nue_gfx_destroy(g);
}

TEST_CASE(pre_device_hooks_and_vulkan_extensions_are_registered_once) {
    Engine e;
    int tag = 0;
    CHECK_EQ(nue_gfx_add_pre_device_hook(nullptr, nullptr), NUE_ERR_INVALID_ARGUMENT);
    CHECK_EQ(nue_gfx_add_pre_device_hook(pre_device, &tag), NUE_OK);
    CHECK_EQ(nue_gfx_add_pre_device_hook(pre_device, &tag), NUE_OK_NOOP);   // same pair: once
    g_hook_calls = 0;
    nuei::gfxi::run_pre_device_hooks(NUE_RENDERER_VULKAN);
    CHECK_EQ(g_hook_calls, 1);
    CHECK_EQ(g_hook_renderer, NUE_RENDERER_VULKAN);
    CHECK_EQ(tag, 1);
    CHECK_EQ(nue_gfx_remove_pre_device_hook(pre_device, &tag), NUE_OK);
    CHECK_EQ(nue_gfx_remove_pre_device_hook(pre_device, &tag), NUE_ERR_NOT_FOUND);
    nuei::gfxi::run_pre_device_hooks(NUE_RENDERER_VULKAN);
    CHECK_EQ(g_hook_calls, 1);

    CHECK_EQ(nue_gfx_add_vulkan_extension("VK_KHR_test_instance", NUE_FALSE), NUE_OK);
    CHECK_EQ(nue_gfx_add_vulkan_extension("VK_KHR_test_instance", NUE_FALSE), NUE_OK_NOOP);
    CHECK_EQ(nue_gfx_add_vulkan_extension("VK_KHR_test_device", NUE_TRUE), NUE_OK);
    CHECK_EQ(nue_gfx_add_vulkan_extension("", NUE_TRUE), NUE_ERR_INVALID_ARGUMENT);
    const std::vector<std::string> inst = nuei::gfxi::extra_vulkan_extensions(false);
    const std::vector<std::string> dev = nuei::gfxi::extra_vulkan_extensions(true);
    bool in_inst = false, in_dev = false, cross = false;
    for (const std::string& s : inst) { in_inst |= s == "VK_KHR_test_instance"; cross |= s == "VK_KHR_test_device"; }
    for (const std::string& s : dev) { in_dev |= s == "VK_KHR_test_device"; cross |= s == "VK_KHR_test_instance"; }
    CHECK(in_inst);
    CHECK(in_dev);
    CHECK(!cross);   // the lists are separate
}

TEST_MAIN_BEGIN
    RUN(offscreen_needs_a_size_and_no_window);
    RUN(native_entry_points_refuse_what_they_cannot_do);
    RUN(pre_device_hooks_and_vulkan_extensions_are_registered_once);
TEST_MAIN_END

TEST_CASE(take_render_thread_moves_the_render_thread) {
    Engine e;
    nue_gfx g = nullptr;
    nue_gfx_desc gd = noop_desc();
    CHECK_EQ(nue_gfx_take_render_thread(nullptr), NUE_ERR_INVALID_HANDLE);
    CHECK_EQ(nue_gfx_create(&gd, &g), NUE_OK);
    nue_result worker_apply = NUE_ERR_WRONG_THREAD, worker_take = NUE_ERR_WRONG_THREAD, worker_present = NUE_ERR_WRONG_THREAD;
    std::thread t([&] {
        worker_take = nue_gfx_take_render_thread(g);
        worker_apply = nue_gfx_apply_pending(g);
        uint32_t frame = 0;
        worker_present = nue_gfx_present(g, &frame);
    });
    t.join();
    CHECK_EQ(worker_take, NUE_OK);
    CHECK(worker_apply != NUE_ERR_WRONG_THREAD);
    CHECK(worker_present != NUE_ERR_WRONG_THREAD);
    // the creating thread is no longer the render thread: a live context refuses it, a bookkeeping-only one has nothing to refuse
    const nue_result old = nue_gfx_apply_pending(g);
    CHECK(old == NUE_ERR_WRONG_THREAD || old == NUE_OK_NOOP);
    CHECK_EQ(nue_gfx_take_render_thread(g), NUE_OK);   // taken back before the destroy
    CHECK(nue_gfx_apply_pending(g) != NUE_ERR_WRONG_THREAD);
    nue_gfx_destroy(g);

    gd.flags = NUE_GFX_SINGLE_THREADED;
    CHECK_EQ(nue_gfx_create(&gd, &g), NUE_OK);
    CHECK_EQ(nue_gfx_take_render_thread(g), NUE_ERR_UNSUPPORTED);
    nue_gfx_destroy(g);
}
