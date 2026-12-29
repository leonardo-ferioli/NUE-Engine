// nue_sample_bootui: the windows of the first run, on their own. It plays what a first run looks like: the folder to use, the
// preparation step by step, and an error, then starts again. Nothing is read or prepared: the numbers are made up to show the window.
//
//   nue_sample_bootui                        real window, platform default renderer
//   nue_sample_bootui --renderer vulkan      d3d11 | d3d12 | vulkan | metal | opengl | gles | noop  (also config key gfx.renderer)
//   nue_sample_bootui --noop --frames 90     NO window, no GPU, null backend: the CI smoke test (the same code through bgfx's Noop renderer)
//   nue_sample_bootui --hidden --frames 30   real renderer but a hidden window
//
// Closes on the window close button, Escape or after --frames.
#include "nue/entry.h"
#include "nue_bootui/bootui.h"
#include "nuepp/nue.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

struct App {
    bool noop = false, hidden = false;
    int frames_wanted = 0;                  // 0 = until closed
    std::string renderer;
    int frames = 0;
    unsigned kinds = 0;                     // bit per kind of window shown
    nue_window window = nullptr;
    nue_gfx gfx = nullptr;
    nue_bootui ui = nullptr;
    int64_t start_ns = 0;
};
App g;
int g_argc = 0;
char** g_argv = nullptr;

const char* kGame = "NEED FOR SPEED UNDERGROUND 2";
const char* kFiles[] = {"GLOBAL/GLOBALB.LZC", "CARS/SKYLINE/TEXTURES.BIN", "CARS/RX8/VINYLS.BIN", "TRACKS/ROUTEL4RA/STREAML4RA.BUN", "FRONTEND/FRONTB.LZC"};

struct Step { const char* title; const char* unit; int total; float from, to, seconds; const char* say; };
const Step kSteps[] = {
    {"VERIFYING FILES", "FILE", 1847, 0.00f, 0.10f, 1.3f, nullptr},
    {"RECOMPILING SHADERS", "SHADER", 212, 0.10f, 0.18f, 1.3f, nullptr},
    {"RECOMPILING TEXTURES", "TEXTURE", 6119, 0.18f, 0.80f, 4.2f, nullptr},
    {"INSTALLING", nullptr, 0, 0.80f, 0.97f, 1.5f, "COPYING TO NUE LAUNCHER"},
    {"FIRST BOOT", nullptr, 0, 0.97f, 1.00f, 0.9f, "OPENING THE GAME"},
};

void parse_args() {
    for (int i = 1; i < g_argc; ++i) {
        const std::string a = g_argv[i];
        if (a == "--noop") g.noop = true;
        else if (a == "--hidden") g.hidden = true;
        else if (a == "--frames" && i + 1 < g_argc) g.frames_wanted = std::atoi(g_argv[++i]);
        else if (a == "--renderer" && i + 1 < g_argc) g.renderer = g_argv[++i];
        else std::fprintf(stderr, "ignored argument: %s\n", a.c_str());
    }
}

// The window to show `t` seconds into the loop: a message, the five steps, an error.
void window_at(double t, int frame, nue_bootui_window& w, char* doing, size_t doing_size) {
    w = nuepp::init<nue_bootui_window>();
    w.game = kGame;
    if (g.noop) t = double(frame) * 0.2;                       // the smoke test goes through the whole loop in few frames
    t = t - 17.2 * double(long(t / 17.2));
    if (t < 3.0) {
        w.kind = NUE_BOOTUI_MESSAGE;
        w.title = "DROP YOUR GAME FILES";
        w.line_a = "DOCUMENTS \\ NUE RECOMP \\ NEED FOR SPEED UNDERGROUND 2";
        return;
    }
    t -= 3.0;
    for (const Step& s : kSteps) {
        if (t < double(s.seconds)) {
            const float k = float(t / double(s.seconds));
            w.kind = NUE_BOOTUI_LOADING;
            w.title = s.title;
            w.progress = s.from + (s.to - s.from) * k;
            if (s.unit) {
                std::snprintf(doing, doing_size, "%s %d OF %d", s.unit, 1 + int(k * float(s.total - 1)), s.total);
                w.line_b = doing;
                w.line_b_end = kFiles[(frame / 3) % int(sizeof kFiles / sizeof kFiles[0])];
            } else {
                w.line_b = s.say;
            }
            return;
        }
        t -= double(s.seconds);
    }
    nue_bootui_error_window(NUE_BOOTUI_ERROR_DISK_FULL, "NEED 4.2 GB // FREE 1.3 GB", &w);
    w.game = kGame;
}

nue_result on_init(void*, int, char**) {
    parse_args();
    if (!g.renderer.empty()) {
        if (g.renderer == "noop") g.noop = true;
        else nue_config_set_string("gfx.renderer", g.renderer.c_str());
    }
    if (!g.noop) {
        nue_window_desc wd = nuepp::init<nue_window_desc>();
        wd.title = "NUE Recomp";
        wd.width = 1280; wd.height = 720;
        wd.flags = NUE_WINDOW_RESIZABLE | NUE_WINDOW_HIGH_DPI | (g.hidden ? NUE_WINDOW_HIDDEN : 0);
        const nue_result r = nue_window_create(&wd, &g.window);
        if (NUE_FAILED(r)) { std::fprintf(stderr, "window: %s\n", nue_get_last_error_message()); return r; }
    }
    nue_gfx_desc gd = nuepp::init<nue_gfx_desc>();
    gd.window = g.window;
    gd.renderer = g.noop ? NUE_RENDERER_NOOP : NUE_RENDERER_AUTO;
    gd.flags = NUE_GFX_VSYNC;
    gd.width = g.noop ? 1280 : 0; gd.height = g.noop ? 720 : 0;        // 0 = the window's pixel size, followed on resize
    gd.shader_cache_dir = "cache:shaders";
    nue_result r = nue_gfx_create(&gd, &g.gfx);
    if (NUE_FAILED(r)) { std::fprintf(stderr, "gfx: %s\n", nue_get_last_error_message()); return r; }
    nue_gfx_set_auto_events(g.gfx, NUE_TRUE);

    // The right end of the top bar: what the runtime found on this machine.
    char device[160] = "";
    nue_gfx_caps caps = nuepp::init<nue_gfx_caps>();
    if (NUE_SUCCEEDED(nue_gfx_get_caps(g.gfx, &caps))) std::snprintf(device, sizeof device, "%s  \xc2\xb7  %s", caps.adapter_name, caps.renderer_name);
    nue_bootui_desc ud = nuepp::init<nue_bootui_desc>();
    ud.device = device;
    ud.view = 0;
    r = nue_bootui_create(&ud, &g.ui);
    if (NUE_FAILED(r)) return r;
    g.start_ns = nue_time_ns();
    return NUE_OK;
}

nue_app_result on_event(void*, const nue_event* e) {
    if (e->type == NUE_EVENT_QUIT || e->type == NUE_EVENT_WINDOW_CLOSE_REQUESTED) return NUE_APP_QUIT_OK;
    if (e->type == NUE_EVENT_KEY_DOWN && e->payload.key.scancode == NUE_SC_ESCAPE) return NUE_APP_QUIT_OK;
    return NUE_APP_CONTINUE;
}

nue_app_result on_frame(void*) {
    nue_frame_mark();
    switch (nue_gfx_get_state(g.gfx)) {
        case NUE_GFX_STATE_NEEDS_RESET:
            if (NUE_FAILED(nue_gfx_reset_device(g.gfx, NUE_FALSE))) return NUE_APP_QUIT_FAILURE;      // the windows make their GPU objects again by themselves
            break;
        case NUE_GFX_STATE_SUSPENDED: case NUE_GFX_STATE_DEVICE_LOST:
            nue_sleep_ns(16000000, NUE_SLEEP_COARSE);
            return NUE_APP_CONTINUE;
        default: break;
    }
    nue_bootui_window w;
    char doing[64];
    window_at(double(nue_time_ns() - g.start_ns) * 1e-9, g.frames, w, doing, sizeof doing);
    g.kinds |= 1u << w.kind;
    if (NUE_FAILED(nue_bootui_draw(g.ui, g.gfx, &w))) { std::fprintf(stderr, "bootui: draw failed\n"); return NUE_APP_QUIT_FAILURE; }

    uint32_t frame = 0;
    const nue_result pr = nue_gfx_present(g.gfx, &frame);
    if (pr == NUE_ERR_DEVICE_LOST) return NUE_APP_CONTINUE;
    if (NUE_FAILED(pr)) return NUE_APP_QUIT_FAILURE;
    ++g.frames;
    if (g.frames_wanted && g.frames >= g.frames_wanted) return NUE_APP_QUIT_OK;
    return NUE_APP_CONTINUE;
}

void on_quit(void*, nue_result) {
    if (g.ui) { nue_bootui_destroy(g.ui); g.ui = nullptr; }             // before the graphics context: it lets go of its GPU objects
    if (g.gfx) { nue_gfx_destroy(g.gfx); g.gfx = nullptr; }
    if (g.window) { nue_window_destroy(g.window); g.window = nullptr; }
    int kinds = 0;
    for (unsigned b = g.kinds; b; b >>= 1) kinds += int(b & 1u);
    std::printf("bootui: %d frames, %d kinds of window\n", g.frames, kinds);
}

}  // namespace

int NUE_CALL nue_main(int argc, char** argv) {
    g_argc = argc; g_argv = argv;
    bool noop = false;
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--noop") == 0) noop = true;
    nue_init_desc init = nuepp::init<nue_init_desc>();
    init.app_name = "NUE Recomp"; init.app_id = "bootui-sample"; init.org_name = "NUE";
    init.log_level = NUE_LOG_INFO;
    if (noop) { init.backend = NUE_BACKEND_NULL; init.flags |= NUE_INIT_HEADLESS | NUE_INIT_NO_LOG_FILE; }   // CI: no window, no GPU
    nue_app_callbacks cb = nuepp::init<nue_app_callbacks>();
    cb.on_init = on_init; cb.on_event = on_event; cb.on_frame = on_frame; cb.on_quit = on_quit;
    return nue_app_run(&init, &cb, argc, argv);
}
