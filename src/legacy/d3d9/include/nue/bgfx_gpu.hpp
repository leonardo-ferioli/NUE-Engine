// The bgfx adapter: gpu::Gpu on top of bgfx (Direct3D 11 / 12, Vulkan, OpenGL (ES), Metal). The game's frame is rendered into an offscreen
// colour target of the game's own size; present() draws it to the window (scaling is free) and calls bgfx::frame().
#pragma once
#include "nue/gpu.hpp"
#include <memory>
#include <string>

namespace nue::gpu {

enum class Renderer { automatic, d3d11, d3d12, vulkan, opengl, metal, noop };

// What present() would draw into the window: the game's back buffer and where it goes. Handed to a present hook (an upscaler) that may draw it instead.
struct PresentSource {
    uint16_t texture_idx = 0xFFFF;   // bgfx::TextureHandle::idx of the back buffer: sampleable (multisampled: bgfx resolves it when sampled)
    uint32_t width = 0, height = 0;  // its size in pixels (the size the game asked for)
    uint32_t samples = 1;            // its multisampling (1 = none)
    int32_t x = 0, y = 0;            // the letterbox rectangle in the window, in window pixels (the black bars around it are already cleared)
    uint32_t w = 0, h = 0;
    uint32_t window_width = 0, window_height = 0;
};
// Called by present() on the thread that drives the adapter (the one that calls bgfx's API), after the bars around the rectangle were cleared on view_limit - 2 (no clear when the rectangle covers the window) and before
// the frame is submitted. The hook draws on its own views (above view_limit) into the window inside the rectangle and returns true; false = it drew
// nothing and the adapter blits the back buffer itself on view_limit - 1, as without a hook.
using PresentHook = bool (*)(const PresentSource& source, void* user);

struct BgfxOptions {
    void* window = nullptr;                  // native window handle (HWND on Windows); null with Renderer::noop
    void* display = nullptr;                 // native display on Linux (X11 Display*, wl_display*): bgfx's swap chain `ndt`; null elsewhere
    bool wayland = false;                    // the window is a Wayland surface (bgfx::NativeWindowHandleType::Wayland); X11 / default otherwise
    // bgfx is already initialised by someone else (the engine's nue_gfx in MANAGED mode): the adapter neither calls bgfx::init nor bgfx::shutdown
    // (window, renderer, transient sizes and bgfx's log callback are theirs), does not reset bgfx for window size changes (set_window_size only moves
    // the letterbox), and on destruction frees only the bgfx objects it made. It must be created on the thread that initialised bgfx.
    bool external_init = false;
    // Submits the frame instead of bgfx::frame() (with external_init: the owner's present, e.g. nue_gfx_present, which also applies its pending resize /
    // suspend / resume). The number it returns is the owner's frame counter, not bgfx's (read_back then waits a fixed number of frames). Null = bgfx::frame().
    uint32_t (*submit_frame)(void* user) = nullptr;
    void* submit_frame_user = nullptr;
    uint32_t window_width = 1280, window_height = 720;
    Renderer renderer = Renderer::automatic;
    bool vsync = false;
    bool profile_draws = false;              // time every draw (four clock reads each: about 4 % of a draw); off in the dll, on in the replay tool's benchmark
    bool single_threaded = true;             // call bgfx::renderFrame() before init: no render thread (deterministic, easy to debug)
    uint32_t transient_vertex_mb = 64, transient_index_mb = 16;
    void (*log)(const char* message) = nullptr;   // bgfx's own messages: fatal errors and backend warnings (Direct3D errors), one string each
    std::string shader_cache_dir;            // compiled shaders are kept here between runs (empty: no disk cache); avoids a ~20 ms stall per new program
    // bgfx views the adapter may use: 0 .. view_limit - 1 (the last two draw present's picture into the window). Views from 240 belong to the engine
    // (upscalers 240..249, the interface drawn over the picture 250..255). A frame that needs more drops its later passes, copies and read-backs
    // (BgfxStats::views_exhausted) instead of writing into someone else's view. Clamped to 3 .. 256.
    uint32_t view_limit = 240;
    bool rename_copies = true;               // the plan's rename of copies there and back (pass_plan.hpp plan_renames); NUE_NO_RENAME=1 also turns it off
    bool plan_passes = true;                 // the frame plan at Present (bgfx/pass_plan.hpp): depth for depth-less views of a run, depth discards; NUE_NO_PASS_PLAN=1 also turns it off
    PresentHook present_hook = nullptr;      // see PresentHook; also BgfxGpu::set_present_hook
    void* present_hook_user = nullptr;
};

struct BgfxStats {
    uint64_t programs = 0, shader_builds = 0, views = 0, draws = 0;
    double cross_ms = 0, compile_ms = 0;     // SPIR-V -> HLSL/GLSL/MSL and the shader compiler, accumulated
    uint64_t failed_creates = 0;             // bgfx handles that could not be made (limits, memory): the object is missing in the picture
    // Transient vertex / index buffers (BgfxOptions::transient_vertex_mb / transient_index_mb, or the owner's sizes with external_init), counted by the
    // adapter at every allocation: bytes taken by the last presented frame, the largest frame since the start or reset_transient_peaks(), and
    // allocations refused because the buffer was full (each one is a draw that is skipped). bgfx's own transientVbUsed / transientIbUsed, largest seen.
    uint64_t transient_vb_frame = 0, transient_ib_frame = 0, transient_vb_peak = 0, transient_ib_peak = 0;
    uint64_t transient_vb_failures = 0, transient_ib_failures = 0;
    int64_t bgfx_transient_vb_peak = 0, bgfx_transient_ib_peak = 0;
    uint64_t renamed_copies = 0;             // copies there and back renamed by the frame plan (a full-size draw and a blit saved each)
    uint64_t rename_failures = 0;            // frames that read a renamed copy's target before writing it (that frame showed its stale contents; logged)
    uint64_t depth_attached = 0, depth_discards = 0, depth_detached = 0;   // the frame plan (pass_plan.hpp): views given the depth of their run, depth buffers not stored at a pass's end, views whose unused depth was taken away
    uint64_t window_clears = 0;              // presents that cleared the window first (the picture does not cover it: black bars)
    uint64_t presents_by_hook = 0;           // frames whose picture the present hook drew
    uint64_t views_exhausted = 0;            // passes, copies and read-backs dropped because the frame had used every view below BgfxOptions::view_limit
    double frame_call_ms = 0;                // the last frame: time the game thread spent inside bgfx::frame() (sorting and handing over the frame, and waiting for the render thread if it is behind)
    double wait_render_ms = 0, wait_submit_ms = 0;   // the last frame: the game thread waited for the render thread / the render thread waited for the game thread
    double gpu_ms = 0, render_cpu_ms = 0;    // the last frame: GPU time and the CPU time of the backend (render thread), from bgfx's own counters
    const char* renderer_name = "";
};

class BgfxGpu : public Gpu {
public:
    virtual const BgfxStats& stats() const = 0;
    virtual void set_window_size(uint32_t width, uint32_t height) = 0;
    virtual void reset_profile() = 0;
    virtual std::string profile_report() const = 0;   // time inside the adapter's draw and present
    virtual std::string audit() const = 0;            // handles in use against bgfx's limits, memory, failed creations
    virtual void set_present_hook(PresentHook hook, void* user) = 0;
    virtual void reset_transient_peaks() = 0;          // the peaks of BgfxStats start again from the next frame   // null = the adapter's own blit; takes effect at the next present
};

std::unique_ptr<BgfxGpu> create_bgfx_gpu(const BgfxOptions& options, std::string& error);

}  // namespace nue::gpu
