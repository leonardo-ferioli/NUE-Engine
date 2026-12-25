// NUE_GFX_OFFSCREEN and the native access of nue_gfx (API 0.1.9): a real renderer without a window and without a swap chain, drawing into textures, read back with
// bgfx::readTexture; native textures; native passes (ordering, state restored, bgfx keeps drawing afterwards). Nothing is ever shown: there is no window and no sound.
// Renderers: Direct3D 11, Direct3D 12 and Vulkan on whatever the machine has (OpenGL needs a window of its own and is not tried). A renderer that cannot start is
// reported and skipped (no GPU, no driver, CI without a GPU); the test only fails when something that did start misbehaves. Built with -DNUE_WITH_GFX=ON.
#include "nue_test.h"
#include "test_env.h"

#include <bgfx/bgfx.h>
#include <bgfx/nue_native.h>

#include <cstring>
#include <vector>

namespace {

constexpr int kSize = 32;

struct Calls {
    std::vector<int> order;
    int with_device = 0, with_queue = 0;
    bool texture_ok = false;
    uint32_t texture_state = 0;
    uint32_t texture_id = 0;
};
struct PassArg { Calls* calls; int tag; };

void NUE_CALL on_pass(void* ud, nue_gfx g, const nue_gfx_native_pass* p) {
    PassArg* a = static_cast<PassArg*>(ud);
    a->calls->order.push_back(a->tag);
    if (p->device && p->command_list) ++a->calls->with_device;
    if (p->renderer == NUE_RENDERER_VULKAN && p->vk_instance && p->vk_physical_device && p->queue) ++a->calls->with_queue;
    if (p->renderer == NUE_RENDERER_D3D12 && p->queue) ++a->calls->with_queue;
    if (a->tag == 1) {
        nue_gfx_native_texture t;
        NUE_STRUCT_INIT(&t);
        if (NUE_SUCCEEDED(nue_gfx_get_native_texture(g, a->calls->texture_id, &t)) && t.resource && t.native_format && t.width == kSize && t.height == kSize) {
            a->calls->texture_ok = true;
            a->calls->texture_state = t.state;
        }
    }
}

void present_frames(nue_gfx g, int n) {
    for (int i = 0; i < n; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }
}

void run_on(nue_renderer rend) {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;                                   // strict: no fallback
    gd.flags = NUE_GFX_OFFSCREEN | NUE_GFX_DEBUG;
    gd.width = 64; gd.height = 48;
    nue_gfx g = nullptr;
    const nue_result r = nue_gfx_create(&gd, &g);
    if (NUE_FAILED(r) || !g) {
        std::printf("  %s: offscreen context not available here (%s): skipped\n", nue_renderer_name(rend), nue_get_last_error_message());
        return;
    }
    std::printf("  %s offscreen\n", nue_renderer_name(rend));
    CHECK_EQ(nue_gfx_get_renderer(g), rend);
    nue_gfx_native nat;
    NUE_STRUCT_INIT(&nat);
    CHECK(NUE_SUCCEEDED(nue_gfx_get_native(g, &nat)));
    CHECK(nat.bgfx_initialized);
    CHECK_EQ(nat.pixel_width, 64);
    CHECK_EQ(nat.pixel_height, 48);
    CHECK_EQ(nue_gfx_get_state(g), NUE_GFX_STATE_OK);
    nue_gfx_caps caps;
    NUE_STRUCT_INIT(&caps);
    CHECK(NUE_SUCCEEDED(nue_gfx_get_caps(g, &caps)));
    CHECK(caps.max_texture_size >= 2048);

    // draw into a texture and read it back: clear to a colour, blit to a read-back texture
    bgfx::FrameBufferHandle rt = bgfx::createFrameBuffer(kSize, kSize, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    bgfx::TextureHandle dst = bgfx::createTexture2D(kSize, kSize, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    CHECK(bgfx::isValid(rt));
    CHECK(bgfx::isValid(dst));
    const bool can_read = true;                                        // this bgfx has no caps bit for it: every renderer that can start supports blit + read

    // native passes are scheduled out of order on purpose: they must run in view order, and the frame must still render correctly around them
    Calls calls;
    calls.texture_id = bgfx::getTexture(rt).idx;
    PassArg after2{&calls, 2}, after1{&calls, 1}, after0{&calls, 0}, tail{&calls, 99};
    std::vector<uint8_t> pixels(size_t(kSize) * kSize * 4, 0);
    const bool native = rend == NUE_RENDERER_D3D11 || rend == NUE_RENDERER_D3D12 || rend == NUE_RENDERER_VULKAN;
    present_frames(g, 2);                                              // the textures are created on the GPU while bgfx processes these frames
    bgfx::setViewFrameBuffer(1, rt);
    bgfx::setViewRect(1, 0, 0, kSize, kSize);
    bgfx::setViewClear(1, BGFX_CLEAR_COLOR, 0x336699ffu);              // RGBA: (0x33, 0x66, 0x99)
    bgfx::touch(1);
    if (can_read) {
        bgfx::TextureRegion dst_region, src_region;
        dst_region.init(dst);
        src_region.init(bgfx::getTexture(rt));
        bgfx::blit(2, dst_region, src_region);
        bgfx::read(dst_region, pixels.data());
    }
    if (native) {
        CHECK_EQ(nue_gfx_schedule_native_pass(g, 2, on_pass, &after2), NUE_OK);
        CHECK_EQ(nue_gfx_schedule_native_pass(g, 1, on_pass, &after1), NUE_OK);
        CHECK_EQ(nue_gfx_schedule_native_pass(g, 0, on_pass, &after0), NUE_OK);
        CHECK_EQ(nue_gfx_schedule_native_pass(g, 200, on_pass, &tail), NUE_OK);     // a view nobody uses: runs at the end of the frame
    }
    present_frames(g, 8);                                              // the read back arrives a few frames later
    if (can_read) {
        const uint8_t* p = pixels.data() + (size_t(kSize / 2) * kSize + kSize / 2) * 4;
        std::printf("    pixel read back: %02x %02x %02x %02x\n", p[0], p[1], p[2], p[3]);
        CHECK(p[0] == 0x33 && p[1] == 0x66 && p[2] == 0x99);
    } else {
        std::printf("    (read back not supported by this renderer: only the passes are checked)\n");
    }
    if (native) {
        const std::vector<int> want = {0, 1, 2, 99};
        std::printf("    pass order:");
        for (int v : calls.order) std::printf(" %d", v);
        std::printf("\n");
        CHECK(calls.order == want);
        CHECK_EQ(calls.with_device, 4);
        if (rend != NUE_RENDERER_D3D11) CHECK_EQ(calls.with_queue, 4);               // Vulkan: instance, physical device and queue; Direct3D 12: the queue
        CHECK(calls.texture_ok);
        std::printf("    native pass order ok, texture state 0x%x\n", calls.texture_state);
        // outside a pass the state is not given
        nue_gfx_native_texture t;
        NUE_STRUCT_INIT(&t);
        CHECK(NUE_SUCCEEDED(nue_gfx_get_native_texture(g, calls.texture_id, &t)));
        CHECK(t.resource != 0);
        CHECK_EQ(t.state, 0u);
        // passes are one shot
        calls.order.clear();
        present_frames(g, 2);
        CHECK(calls.order.empty());
    } else {
        CHECK_EQ(nue_gfx_schedule_native_pass(g, 0, on_pass, &after0), NUE_ERR_UNSUPPORTED);
    }

    // two views on the same target with different rectangles and partial clears: the picture must be the same on every renderer, and on Vulkan the two views are ONE render pass
    // (a view rectangle change no longer ends the pass: the pass covers the whole target, the rectangles are viewport + scissor, partial clears are quads)
    {
        std::vector<uint8_t> merged(size_t(kSize) * kSize * 4, 0);
        uint32_t merged_passes = 99;
        for (int i = 0; i < 6; ++i) {
            bgfx::setViewFrameBuffer(3, rt);
            bgfx::setViewRect(3, 0, 0, kSize / 2, kSize);
            bgfx::setViewClear(3, BGFX_CLEAR_COLOR, 0xff0000ffu);          // RGBA: red
            bgfx::touch(3);
            bgfx::setViewFrameBuffer(4, rt);
            bgfx::setViewRect(4, kSize / 2, 0, kSize / 2, kSize);
            bgfx::setViewClear(4, BGFX_CLEAR_COLOR, 0x0000ffffu);          // RGBA: blue
            bgfx::touch(4);
            if (i == 5) {
                bgfx::TextureRegion dst_region, src_region;
                dst_region.init(dst);
                src_region.init(bgfx::getTexture(rt));
                bgfx::blit(5, dst_region, src_region);
                bgfx::read(dst_region, merged.data());
                bgfx::nue::PassStats ps;
                if (rend == NUE_RENDERER_VULKAN && bgfx::nue::getPassStats(&ps)) merged_passes = ps.passes;     // the last finished frame had the same two views
            }
            present_frames(g, 1);
        }
        present_frames(g, 6);
        const uint8_t* left = merged.data() + (size_t(kSize / 2) * kSize + 4) * 4;
        const uint8_t* right = merged.data() + (size_t(kSize / 2) * kSize + kSize - 4) * 4;
        std::printf("    two rectangles on one target: left %02x%02x%02x right %02x%02x%02x\n", left[0], left[1], left[2], right[0], right[1], right[2]);
        CHECK(left[0] == 0xff && left[1] == 0x00 && left[2] == 0x00);
        CHECK(right[0] == 0x00 && right[1] == 0x00 && right[2] == 0xff);
        if (rend == NUE_RENDERER_VULKAN) { std::printf("    render passes for the two views: %u\n", merged_passes); CHECK_EQ(merged_passes, 1u); }
        // GPU time per render pass (gfx.pass_times, Vulkan timestamps around every pass): the same frame for long enough that the results of one of them are back
        if (rend == NUE_RENDERER_VULKAN) {
            for (int i = 0; i < 24; ++i) {
                bgfx::setViewFrameBuffer(3, rt);
                bgfx::setViewRect(3, 0, 0, kSize, kSize);
                bgfx::setViewClear(3, BGFX_CLEAR_COLOR, 0xff0000ffu);
                bgfx::touch(3);
                present_frames(g, 1);
            }
            bgfx::nue::PassTime times[8];
            uint32_t serial = 0;
            uint64_t span = 0;
            const uint32_t count = bgfx::nue::getPassTimes(times, 8, &serial, &span);
            std::printf("    pass times: %u pass(es) in the last frame read back (serial %u), span %.3f ms", count, serial, double(span) / 1e6);
            if (count) std::printf("; pass 0: view %u, %ux%u, flags 0x%x, %.3f ms", unsigned(times[0].view), unsigned(times[0].width), unsigned(times[0].height), unsigned(times[0].flags), double(times[0].gpuNs) / 1e6);
            std::printf("; swap chains created %u\n", bgfx::nue::getSwapChainCreations());
            CHECK_EQ(count, 1u);
            CHECK(serial > 0);
            if (count) {
                CHECK_EQ(times[0].view, 3);
                CHECK_EQ(times[0].width, kSize);
                CHECK_EQ(times[0].height, kSize);
                CHECK(times[0].flags & BGFX_CLEAR_COLOR);
                CHECK(times[0].framebuffer != UINT16_MAX);
                CHECK(times[0].gpuNs < 1000000000ull);                    // a timestamp difference, not garbage
            }
        }
    }

    // the swap chain does not exist, so a resize only moves the size bgfx reports
    CHECK(NUE_SUCCEEDED(nue_gfx_resize(g, 96, 80)));
    present_frames(g, 2);
    NUE_STRUCT_INIT(&nat);
    nue_gfx_get_native(g, &nat);
    CHECK_EQ(nat.pixel_width, 96);
    CHECK_EQ(nat.pixel_height, 80);

    bgfx::destroy(dst);
    bgfx::destroy(rt);
    present_frames(g, 2);
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(offscreen_and_native_access) {
    nue_test::Engine e;
    nue_config_set_int("gfx.pass_times", 4);                        // the most expensive render passes, with gfx.stats_interval (Vulkan)
    nue_config_set_int("gfx.stats_interval", 6);                    // the frame timing log line (gfx.stats_interval): exercised here; its text is checked in tests/gfx/local
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    // extra Vulkan extensions are process wide and read when a Vulkan context is created: one that exists on every driver with it and one that does not exist (skipped, never fatal)
    CHECK_EQ(nue_gfx_add_vulkan_extension("VK_KHR_external_memory_capabilities", NUE_FALSE), NUE_OK);
    CHECK_EQ(nue_gfx_add_vulkan_extension("VK_KHR_external_memory", NUE_TRUE), NUE_OK);
    CHECK_EQ(nue_gfx_add_vulkan_extension("VK_NUE_extension_that_does_not_exist", NUE_TRUE), NUE_OK);
    run_on(NUE_RENDERER_VULKAN);
}

TEST_CASE(offscreen_argument_rules) {
    nue_test::Engine e;
    nue_gfx g = nullptr;
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = NUE_RENDERER_D3D11;
    gd.flags = NUE_GFX_OFFSCREEN;
    CHECK(NUE_FAILED(nue_gfx_create(&gd, &g)));                        // no size
    CHECK(g == nullptr);
    nue_window_desc wd;
    NUE_STRUCT_INIT(&wd);
    wd.width = 64; wd.height = 64;
    nue_window w = nullptr;
    nue_window_create(&wd, &w);
    gd.window = w;
    gd.width = 64; gd.height = 64;
    CHECK(NUE_FAILED(nue_gfx_create(&gd, &g)));                        // a window and OFFSCREEN together
    CHECK(g == nullptr);
    nue_window_destroy(w);
}

TEST_MAIN_BEGIN
    RUN(offscreen_argument_rules);
    RUN(offscreen_and_native_access);
TEST_MAIN_END
