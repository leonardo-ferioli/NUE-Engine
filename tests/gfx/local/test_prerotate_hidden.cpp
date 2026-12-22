// OPTIONAL local test (-DNUE_GFX_LOCAL_TESTS=ON, Windows, needs a GPU with Vulkan; never run in CI): the Vulkan swap chain pre-rotation of the bgfx patch (docs/GFX.md), on a
// HIDDEN window. A desktop surface is never rotated, so the rotation is simulated (config gfx.vk_prerotate_simulate = 90 / 180 / 270): the renderer does everything it does on a
// phone held in landscape (rotated vertex shaders, mapped view rectangles, scissors and clears, the swap chain image in the "panel's" orientation) except that the swap chain
// is created with the identity transform. The captured image is the panel's: the logical picture must be in it turned clockwise by that angle.
// What this cannot check: that a real driver accepts the transform and the compositor stops rotating (only a phone can).
#include "nue_test.h"
#include "test_env.h"

#include "../../../samples/hello_gfx/draw.hpp"

#include <bgfx/nue_native.h>

#include <algorithm>
#include <cstdlib>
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

const Rgb kGrey = {0x40, 0x40, 0x40}, kRed = {0xff, 0, 0}, kGreen = {0, 0xff, 0}, kBlue = {0, 0, 0xff}, kWhite = {0xff, 0xff, 0xff}, kYellow = {0xff, 0xff, 0}, kMagenta = {0xff, 0, 0xff};

// The logical picture, LW x LH: grey, a coloured square in every corner (red top left, green top right, blue bottom right, white bottom left), a yellow strip at the
// top centre made by a view with a rectangle of its own and a clear (a clear of a part of the target), and a magenta quad over everything cut by a scissor to a
// square at the left centre.
void draw_picture(const hello_gfx::Pipeline& pipe, int LW, int LH) {
    const float w = float(LW), h = float(LH);
    bgfx::setViewFrameBuffer(0, BGFX_INVALID_HANDLE);
    bgfx::setViewClear(0, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x404040ffu, 1.0f, 0);
    bgfx::setViewRect(0, 0, 0, uint16_t(LW), uint16_t(LH));
    hello_gfx::Pipeline::set_view_2d(0, LW, LH);
    bgfx::touch(0);
    pipe.quad(0, 0, 0, w * 0.2f, h * 0.2f, 0xff0000ffu /* red */, pipe.white);
    pipe.quad(0, w * 0.8f, 0, w * 0.2f, h * 0.2f, 0xff00ff00u /* green */, pipe.white);
    pipe.quad(0, w * 0.8f, h * 0.8f, w * 0.2f, h * 0.2f, 0xffff0000u /* blue */, pipe.white);
    pipe.quad(0, 0, h * 0.8f, w * 0.2f, h * 0.2f, 0xffffffffu /* white */, pipe.white);

    bgfx::setViewFrameBuffer(1, BGFX_INVALID_HANDLE);
    bgfx::setViewClear(1, BGFX_CLEAR_COLOR, 0xffff00ffu /* yellow */, 1.0f, 0);
    bgfx::setViewRect(1, uint16_t(LW * 4 / 10), 0, uint16_t(LW * 2 / 10), uint16_t(LH / 10));
    bgfx::touch(1);

    bgfx::setViewFrameBuffer(2, BGFX_INVALID_HANDLE);
    bgfx::setViewClear(2, BGFX_CLEAR_NONE);
    bgfx::setViewRect(2, 0, 0, uint16_t(LW), uint16_t(LH));
    hello_gfx::Pipeline::set_view_2d(2, LW, LH);
    bgfx::setScissor(0, uint16_t(LH * 45 / 100), uint16_t(LW / 10), uint16_t(LH / 10));
    pipe.quad(2, 0, 0, w, h, 0xffff00ffu /* magenta */, pipe.white);
}

// Where a point of the logical picture is in the panel's image when the picture is turned clockwise by `degrees` (written from the definition of the rotation, not from the
// renderer's code): 90: the top left corner of the picture is the top right corner of the image.
void to_panel(int degrees, int LW, int LH, float lx, float ly, int* px, int* py) {
    switch (degrees) {
        case 90: *px = int(float(LH) - ly); *py = int(lx); break;
        case 180: *px = int(float(LW) - lx); *py = int(float(LH) - ly); break;
        case 270: *px = int(ly); *py = int(float(LW) - lx); break;
        default: *px = int(lx); *py = int(ly); break;
    }
}

bool capture_of(nue_gfx g, const hello_gfx::Pipeline& pipe, int LW, int LH, Capture& cap) {
    cap.got = false;
    for (int i = 0; i < 16 && !cap.got; ++i) {
        draw_picture(pipe, LW, LH);
        if (i == 2) nue_gfx_request_capture(g, on_capture, &cap);
        uint32_t n = 0;
        nue_gfx_present(g, &n);
    }
    return cap.got;
}

}  // namespace

static std::string g_root;
static bool start_engine() {
    static std::string root_keep, user_keep;
    root_keep = nue_test::unique_temp_dir("gfx_prerotate");
    user_keep = root_keep + "/user";
    g_root = root_keep;
    nue_init_desc d;
    NUE_STRUCT_INIT(&d);
    d.api_version = NUE_API_VERSION;
    d.app_name = "NUE gfx prerotate test"; d.app_id = "nue-gfx-prerotate"; d.org_name = "NUE";
    d.backend = NUE_BACKEND_SDL3;
    d.flags = NUE_INIT_NO_CRASH_HANDLER | NUE_INIT_NO_LOG_FILE;                 // NOT headless: the window needs a real HWND
    d.game_data_path = root_keep.c_str();
    d.user_data_path = user_keep.c_str();
    d.log_level = NUE_LOG_INFO;
    return NUE_SUCCEEDED(nue_init(&d));
}

// One Vulkan context on a hidden 320x240 window with the rotation simulated by `degrees` (0: pre-rotation asked for, the surface is not rotated).
static void run_rotated(int degrees) {
    const int WW = 320, WH = 240;                                              // the window = the "panel"
    const int LW = (degrees == 90 || degrees == 270) ? WH : WW;                // the logical picture
    const int LH = (degrees == 90 || degrees == 270) ? WW : WH;
    nue_config_set_bool("gfx.vk_prerotate", NUE_TRUE);
    nue_config_set_int("gfx.vk_prerotate_simulate", degrees);

    nue_window_desc wd;
    NUE_STRUCT_INIT(&wd);
    wd.title = "nue gfx hidden prerotate test";
    wd.width = WW; wd.height = WH;
    wd.flags = NUE_WINDOW_HIDDEN;                                             // hidden: nothing appears on the desktop
    nue_window w = nullptr;
    CHECK(NUE_SUCCEEDED(nue_window_create(&wd, &w)));
    CHECK(!nue_window_is_visible(w));

    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.window = w;
    gd.renderer = NUE_RENDERER_VULKAN;
    gd.flags = NUE_GFX_CAPTURE | NUE_GFX_DEBUG;
    nue_gfx g = nullptr;
    const nue_result r = nue_gfx_create(&gd, &g);
    if (!g) {
        std::printf("  Vulkan is not available here (skipped): %s\n", NUE_FAILED(r) ? nue_get_last_error_message() : "");
        nue_window_destroy(w);
        return;
    }
    hello_gfx::Pipeline pipe;
    CHECK(pipe.init());

    Capture cap;
    CHECK(capture_of(g, pipe, LW, LH, cap));
    std::printf("  simulated %d degrees: logical picture %dx%d, panel image %dx%d, renderer reports %u degrees\n", degrees, LW, LH, cap.w, cap.h, bgfx::nue::getVulkanRotation());
    CHECK_EQ(bgfx::nue::getVulkanRotation(), uint32_t(degrees));
    CHECK_EQ(cap.w, WW);                                                       // the swap chain image is the panel's
    CHECK_EQ(cap.h, WH);
    if (cap.got && cap.w == WW && cap.h == WH) {
        // the four corners, as literals: a picture turned clockwise by 90 has its top left corner at the image's top right
        const Rgb tl = at(cap, 6, 6), tr = at(cap, WW - 7, 6), br = at(cap, WW - 7, WH - 7), bl = at(cap, 6, WH - 7);
        std::printf("    image corners: top left %02x%02x%02x, top right %02x%02x%02x, bottom right %02x%02x%02x, bottom left %02x%02x%02x\n", tl.r, tl.g, tl.b, tr.r, tr.g, tr.b,
                    br.r, br.g, br.b, bl.r, bl.g, bl.b);
        switch (degrees) {
            case 0: CHECK(near(tl, kRed)); CHECK(near(tr, kGreen)); CHECK(near(br, kBlue)); CHECK(near(bl, kWhite)); break;
            case 90: CHECK(near(tr, kRed)); CHECK(near(br, kGreen)); CHECK(near(bl, kBlue)); CHECK(near(tl, kWhite)); break;
            case 180: CHECK(near(br, kRed)); CHECK(near(bl, kGreen)); CHECK(near(tl, kBlue)); CHECK(near(tr, kWhite)); break;
            case 270: CHECK(near(bl, kRed)); CHECK(near(tl, kGreen)); CHECK(near(tr, kBlue)); CHECK(near(br, kWhite)); break;
        }
        // points of the logical picture, through the definition of the rotation
        const auto check = [&](float lx, float ly, Rgb want, const char* what) {
            int px = 0, py = 0;
            to_panel(degrees, LW, LH, lx, ly, &px, &py);
            px = std::min(std::max(px, 0), WW - 1); py = std::min(std::max(py, 0), WH - 1);
            const Rgb got = at(cap, px, py);
            if (!near(got, want)) std::printf("    %s: logical (%.0f, %.0f) -> image (%d, %d) is %02x%02x%02x\n", what, lx, ly, px, py, got.r, got.g, got.b);
            CHECK(near(got, want));
        };
        const float w2 = float(LW), h2 = float(LH);
        check(w2 * 0.5f, h2 * 0.75f, kGrey, "background");
        check(w2 * 0.5f, h2 * 0.05f, kYellow, "strip cleared by a view with its own rectangle");
        check(w2 * 0.5f, h2 * 0.15f, kGrey, "below the strip");
        check(w2 * 0.3f, h2 * 0.05f, kGrey, "left of the strip");
        check(w2 * 0.7f, h2 * 0.05f, kGrey, "right of the strip");
        check(w2 * 0.05f, h2 * 0.5f, kMagenta, "quad inside its scissor");
        check(w2 * 0.2f, h2 * 0.5f, kGrey, "right of the scissor");
        check(w2 * 0.05f, h2 * 0.4f, kGrey, "above the scissor");
        check(w2 * 0.05f, h2 * 0.6f, kGrey, "below the scissor");
        check(w2 * 0.1f, h2 * 0.1f, kRed, "red square");
        check(w2 * 0.9f, h2 * 0.1f, kGreen, "green square");
        check(w2 * 0.9f, h2 * 0.9f, kBlue, "blue square");
        check(w2 * 0.1f, h2 * 0.9f, kWhite, "white square");
    }

    pipe.shutdown();
    CHECK(!nue_window_is_visible(w));
    nue_gfx_destroy(g);
    nue_window_destroy(w);
    nue_config_remove("gfx.vk_prerotate");
    nue_config_remove("gfx.vk_prerotate_simulate");
}

TEST_CASE(vulkan_prerotation_simulated_on_a_hidden_window) {
    CHECK(start_engine());
    run_rotated(0);        // asked for on a surface that is not rotated: nothing changes
    run_rotated(90);
    run_rotated(180);
    run_rotated(270);
    nue_shutdown();
    std::error_code ec;
    std::filesystem::remove_all(g_root, ec);
}

TEST_MAIN_BEGIN
    RUN(vulkan_prerotation_simulated_on_a_hidden_window);
TEST_MAIN_END
