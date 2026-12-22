/*
 * NUE engine - legacy ABI: the Direct3D 9 layer drawing into a nue_gfx context (library nue_d3d9_gfx, src/legacy/d3d9/gfx).
 *
 * How a host shows the picture of a Direct3D 9 game, the same on every platform:
 *
 *     nue_window_create(...)                   the window: SDL3 backend on desktop, the Android backend's ANativeWindow on Android
 *     nue_gfx_create(window, MANAGED)          bgfx on that window, renderer per platform (Direct3D 11 on Windows, Vulkan on Android)
 *     nue::d3d9::create_gfx_device(gfx, ...)   this header: the Direct3D 9 layer on that bgfx
 *     device().reset(params)                   the game's CreateDevice: back buffer size, format, depth
 *     ... the game's facade drives device() (Level A, nue/d3d9_device.hpp) ...
 *     device().present()                       the back buffer is fitted into the window; nue_gfx_present submits the frame
 *
 * The layer never creates, adopts or polls a window: the window's size reaches it through nue_gfx (NUE_GFX_NOTIFY_RESIZED) and only moves the
 * letterbox; the game's back buffer keeps the size the game asked for. The game's COM objects, guest pointers and calling convention stay in the
 * game's facade, outside the engine.
 *
 * Device loss, with Direct3D 9's meaning. While nue_gfx is SUSPENDED (Android: the surface is gone), DEVICE_LOST or ORPHANED, the device is lost:
 * test_cooperative_level() and present() return Status::device_lost and draws and clears do nothing. When nue_gfx re-creates its device (generation
 * changes: a new ANativeWindow on Android, nue_gfx_reset_device), the layer makes its GPU objects again at once (textures from their kept copies,
 * see LayerOptions::texture_copy_mb) and reports Status::device_not_reset until the game calls reset(), as Direct3D 9 does after a lost device.
 *
 * Thread: every call on the render thread, the thread that called nue_gfx_create. The nue_gfx context must outlive the device.
 *
 * Worker mode (GfxDeviceOptions::worker_thread): the device runs on a worker thread of its own, like DXVK's command-stream thread. The creating thread
 * keeps calling device() (and nothing else changes for the facade), but it only records the calls; the worker replays them on the layer, the bgfx
 * adapter and nue_gfx. The worker takes the render thread (nue_gfx_take_render_thread, API 0.2.1) when the device is made and gives it back when the
 * device is destroyed (on the creating thread, which then is the render thread again). Meanwhile the host must not call [render] nue_gfx functions on
 * its own thread, and the present hook runs on the worker. Present waits only for the previous frame (the game runs at most one frame ahead) and
 * answers with the state of the last frame the worker finished; TestCooperativeLevel waits for the worker only while the device is not usable.
 * Needs a context where bgfx has its own render thread (not NUE_GFX_SINGLE_THREADED). The pictures are the same as without the worker.
 * C++17; no operating system type, no guest pointer.
 */
#ifndef NUE_LEGACY_D3D9_GFX_HPP
#define NUE_LEGACY_D3D9_GFX_HPP

#include "nue/gfx.h"
#include <cstdint>
#include <memory>
#include <string>

namespace nue::d3d9 {

class Device;          // Level A: nue/d3d9_device.hpp (library nue_d3d9)
class Layer;           // the layer itself: nue/d3d9_layer.hpp
struct LayerOptions;   // nue/d3d9_layer.hpp

struct GfxDeviceStats {
    uint32_t generation = 0;       // nue_gfx_native.generation the layer's GPU objects belong to
    uint64_t device_resets = 0;    // times the layer re-made its GPU objects for a new nue_gfx device
    uint64_t lost_presents = 0;    // presents refused while the device was lost
    uint64_t lost_draws = 0;       // draws and clears dropped while the device was lost
    uint64_t presents_by_hook = 0; // frames whose picture the present hook drew (see set_present_hook)
    // bgfx's transient vertex / index buffers (nue_gfx_desc's transient sizes), counted at every allocation: bytes taken by the last frame, the largest
    // frame since the device was made or reset_transient_peaks(), and allocations refused because the buffer was full (each is a skipped draw).
    // bgfx_transient_*_peak: bgfx's own Stats::transientVbUsed / transientIbUsed, largest seen. Size the buffers from the peaks of a long race, with margin.
    uint64_t transient_vb_frame = 0, transient_ib_frame = 0, transient_vb_peak = 0, transient_ib_peak = 0;
    uint64_t transient_vb_failures = 0, transient_ib_failures = 0;
    int64_t bgfx_transient_vb_peak = 0, bgfx_transient_ib_peak = 0;
    // the adapter's frame plan for tiled GPUs (GfxDeviceOptions::plan_passes), since the device was made: views given their run's depth, depth
    // buffers not stored at a pass's end, views whose unused depth was taken away (their pass neither loads nor stores it)
    uint64_t depth_attached = 0, depth_discards = 0, depth_detached = 0;
    uint64_t renamed_copies = 0;   // copies there and back the plan renamed (the game's glows on a copy of a target: a full-size draw and a blit saved each)
    uint64_t rename_failures = 0;  // frames that read such a target before writing it after a renamed frame: that frame showed stale contents (logged)
};

// bgfx views: the layer uses 0..239 only; its present clears the black bars on 238 (only when the picture does not cover the window) and blits on 239. 240..255 are the engine's (upscalers 240..249, the
// interface drawn over the picture 250..255).
//
// What present would draw into the window, for a present hook (an upscaler, nue_upscale) that draws it instead.
struct PresentSource {
    uint16_t texture_idx = 0xFFFF;   // bgfx::TextureHandle::idx of the game's back buffer: sampleable (multisampled: bgfx resolves it when it is sampled)
    uint32_t width = 0, height = 0;  // its size in pixels: the resolution the game asked for (the render size)
    uint32_t samples = 1;            // its multisampling (1 = none)
    int32_t x = 0, y = 0;            // where it goes: the letterbox rectangle in the window, in window pixels (the bars around it are already cleared)
    uint32_t w = 0, h = 0;
    uint32_t window_width = 0, window_height = 0;
};
// Called inside device().present(), on the render thread, after the bars around the rectangle were cleared (view 238; no clear when the rectangle covers the window) and before nue_gfx_present. The hook draws the back
// buffer into the window inside the rectangle on its own views (240..249) and returns true; false = it drew nothing (upscaler unavailable or off) and
// the layer blits the back buffer itself (view 239). The texture handle is valid for this call: it changes when the game resets the device or nue_gfx
// re-creates its device.
using PresentHook = bool (*)(const PresentSource& source, void* user);

struct GfxDeviceOptions {
    bool worker_thread = false;       // the device runs on a worker thread (see above)
    uint32_t worker_copy_mb = 256;    // worker mode: memory for the copies of buffers and texture levels the game locks again (served without waiting)
    bool rename_copies = true;        // the plan's rename of copies there and back (BgfxStats::renamed_copies; one possible wrong frame: see pass_plan.hpp)
    bool plan_passes = true;          // the adapter's frame plan for tiled GPUs (depth for depth-less views of a run, depth discards); same pictures.
                                      // The layer's own switches for tiled GPUs are LayerOptions::defer_clears / skip_color_loads / clear_unused_stencil
};

class GfxDevice {
public:
    virtual ~GfxDevice() = default;
    // Level A for the game's facade. Its test_cooperative_level, present and reset follow nue_gfx's state (see above); everything else is the layer's.
    virtual Device& device() = 0;
    virtual GfxDeviceStats stats() const = 0;   // worker mode: waits until the worker has run everything recorded (for logs every few seconds, not every frame);
                                                // on the thread that runs the device (the present hook's, in worker mode the worker) it reads them at once
    virtual GfxDeviceStats last_frame_stats() const = 0;   // a copy taken at the end of every Present: any thread, any time (the present hook
                                                           // included), never waits; as of the last Present that finished
    virtual Layer& layer() = 0;   // statistics, reports and debug aids of the layer (LayerStats, audit())
    // Null = the layer's own blit. Takes effect at the next present; may be changed between frames (upscaler switched on or off).
    virtual void set_present_hook(PresentHook hook, void* user) = 0;
    virtual void reset_transient_peaks() = 0;   // the transient peaks of stats() start again from the next frame (e.g. after each log line)
    virtual bool worker_thread() const = 0;     // the device runs on its own worker thread (GfxDeviceOptions::worker_thread)
};

// Makes the layer on `gfx`, which must be a MANAGED context (bgfx initialised by nue_gfx_create; NUE_GFX_PREPARE_ONLY is refused) created on this
// thread. Compiled shaders are kept in nue_gfx's shader cache (nue_gfx_desc.shader_cache_dir), and LayerOptions::program_list defaults to
// nue_programs.txt there. Null and `error` set on failure.
std::unique_ptr<GfxDevice> create_gfx_device(nue_gfx gfx, const LayerOptions& options, std::string& error);
std::unique_ptr<GfxDevice> create_gfx_device(nue_gfx gfx, const LayerOptions& options, const GfxDeviceOptions& device_options, std::string& error);

}  // namespace nue::d3d9

#endif  /* NUE_LEGACY_D3D9_GFX_HPP */
