// NUE's renderer as a raster::Device: the module nue_legacy_raster_bgfx, over the submodule third_party/nue_bgfx. Pixel programs become SPIR-V, written by the module itself, in bgfx's shader container.
#pragma once

#include "nue_legacy/raster/device.hpp"

#include <memory>

namespace nue::legacy::raster {

struct BgfxOptions {
    void* window = nullptr;                // native window (HWND, X11 Window, wl_surface, ANativeWindow, CAMetalLayer); null: no window, present() draws nothing (tests)
    void* display = nullptr;               // X11 Display or wl_display
    bool wayland = false;
    uint32_t width = 0, height = 0;        // of the window, in pixels
    bool vsync = true;
    bool external_init = false;            // bgfx is already initialised by nue_gfx: the device neither starts nor stops it. A width and a height say that there is a window to present to
    const char* renderer = nullptr;        // "vulkan", "d3d11", "d3d12", "opengl", "opengles", "metal", or "noop", which draws nothing; null: bgfx's choice

    // Caps::read_target. It works on every renderer, by a copy of the target before each draw that reads it, and that is what a layer does without it; so a layer hears of it only when it is asked for.
    bool read_target = false;
    // bgfx draws on the thread that calls the device, not on one of its own: read_back waits for one frame less, and the drawing costs that thread time. Not with external_init.
    bool single_threaded = false;
    // With external_init: what ends a frame in place of bgfx::frame(), so that the engine gets to do it (nue_gfx_present).
    void (*submit_frame)(void* user) = nullptr;
    void* submit_user = nullptr;

    // What the device may take of bgfx. When it runs out of something it sends off what it has, and goes on in another frame of bgfx.
    uint32_t first_view = 0, view_limit = 512;                 // view_limit views from first_view on
    uint32_t program_limit = 384;          // programs that are ready in bgfx, which holds 512. The one that was not used for longest makes room, and is made again when it is needed
    uint32_t scratch_limit = 64;           // textures kept for copies and uploads
};
// Null with a line in the log when bgfx cannot start.
std::unique_ptr<Device> create_bgfx_device(const BgfxOptions& options);

// The window has another size, in pixels. False when the device is not one of these.
bool resize_bgfx_device(Device& device, uint32_t width, uint32_t height);

}  // namespace nue::legacy::raster
