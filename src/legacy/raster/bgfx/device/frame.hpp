// bgfx itself, and the frame that is being put together. bgfx takes a frame as views, which it draws one after the other; a view has one target, and its copies come before its draws. This class hands the
// views out, so that everything happens in the order in which a layer asks for it, and sends the frame off when something in it runs out.
#pragma once

#include "nue_legacy/raster/bgfx/device.hpp"

#include <bgfx/bgfx.h>

#include <memory>
#include <string>

namespace nue::legacy::raster::gpu {

struct Target {
    bgfx::FrameBufferHandle buffer = BGFX_INVALID_HANDLE;      // invalid: the window
    uint32_t width = 0, height = 0;
};
struct Clear {
    uint16_t what = 0;                                         // BGFX_CLEAR_COLOR | _DEPTH | _STENCIL
    uint32_t color = 0;                                        // 0xRRGGBBAA
    float depth = 1;
    uint8_t stencil = 0;
};

class Callback;

class Frame {
public:
    // Null with the reason in `error` when bgfx does not start.
    static std::unique_ptr<Frame> start(const BgfxOptions& options, std::string& error);
    ~Frame();
    Frame(const Frame&) = delete;
    Frame& operator=(const Frame&) = delete;

    const bgfx::Caps& caps() const { return *bgfx::getCaps(); }
    bool draws_nothing() const { return caps().rendererType == bgfx::RendererType::Noop; }
    bool has_window() const { return window_; }
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    void resize(uint32_t width, uint32_t height);

    // The number of the frame that is being put together, from 1. Something that was used in an earlier one is free: bgfx has drawn that before it takes what is uploaded now.
    uint32_t now() const { return now_; }

    // A view to draw to `target` in: the open one when it is the same target.
    bgfx::ViewId draws(const Target& target);
    // A view for copies that come after everything so far. `target`: what is drawn to next, when that is known; its draws can go to the same view.
    bgfx::ViewId copies(const Target& target);
    // A new view that begins with a clear.
    bgfx::ViewId clears(const Target& target, const Clear& clear);

    // Makes sure that this many draws and copies, and the vertices and indices, still fit: when they do not, the frame goes off now and another one begins. False when they do not fit in any.
    bool make_room(uint32_t draws, uint32_t copies, uint32_t vertices = 0, uint32_t indices = 0, const bgfx::VertexLayout* layout = nullptr);

    uint32_t flush();                                          // draws what there is, and shows nothing. The number bgfx gives the frame
    void finish();                                             // draws it and shows the window: the end of a console's frame

private:
    Frame() = default;
    bgfx::ViewId next(const Target& target);
    void begin();

    std::unique_ptr<Callback> callback_;
    bool own_ = false, window_ = false;
    void (*submit_)(void* user) = nullptr;
    void* submit_user_ = nullptr;
    uint32_t width_ = 0, height_ = 0, reset_ = 0;
    bgfx::SwapChain chain_;                                    // of the window
    uint32_t first_ = 0, limit_ = 0;                           // the views that are ours
    uint32_t most_draws_ = 0, most_copies_ = 0;

    uint32_t now_ = 1, views_ = 0, draws_ = 0, copies_ = 0;
    bool open_ = false, drawn_ = false, clears_ = false;       // the view that was handed out last: there is one, something is drawn in it, it begins with a clear
    bgfx::ViewId view_ = 0;
    Target target_;
};

}  // namespace nue::legacy::raster::gpu
