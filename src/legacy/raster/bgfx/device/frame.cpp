#include "frame.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nue::legacy::raster::gpu {

// What bgfx has to say goes to NUE's log. Its own answer to a fatal error ends the process, for which a lost graphics card is no reason: it goes on with a renderer that draws nothing.
class Callback final : public bgfx::CallbackI {
public:
    void fatal(const char* file, uint16_t line, bgfx::Fatal::Enum code, const char* text) override {
        nue_log_write(NUE_LOG_ERROR, "raster", nullptr, 0, "bgfx: %s:%u: error %d: %s", file ? file : "", unsigned(line), int(code), text ? text : "");
        if (code == bgfx::Fatal::DebugCheck) std::abort();                       // a mistake in the calls of this module, and only a debug build of bgfx looks for them
    }
    void traceVargs(const char* file, uint16_t line, const char* format, va_list arguments) override {
        char text[1024];
        const int length = std::vsnprintf(text, sizeof text, format, arguments);
        if (length > 0 && length < int(sizeof text) && text[length - 1] == '\n') text[length - 1] = 0;
        nue_log_write(NUE_LOG_DEBUG, "bgfx", nullptr, 0, "%s:%u: %s", file ? file : "", unsigned(line), text);
    }
    void screenShot(const char*, uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, const void*, uint32_t, bool) override {}
};

namespace {

bool renderer_named(const char* name, bgfx::RendererType::Enum& type) {
    static constexpr struct { const char* name; bgfx::RendererType::Enum type; } known[] = {
        {"vulkan", bgfx::RendererType::Vulkan}, {"d3d11", bgfx::RendererType::Direct3D11}, {"d3d12", bgfx::RendererType::Direct3D12}, {"opengl", bgfx::RendererType::OpenGL},
        {"opengles", bgfx::RendererType::OpenGLES}, {"metal", bgfx::RendererType::Metal}, {"noop", bgfx::RendererType::Noop},
    };
    for (const auto& k : known) if (!std::strcmp(k.name, name)) return type = k.type, true;
    return false;
}

// Asked for a renderer that it was built without, bgfx starts another one.
bool built_with(bgfx::RendererType::Enum type) {
    bgfx::RendererType::Enum all[bgfx::RendererType::Count];
    const uint8_t count = bgfx::getSupportedRenderers(uint8_t(bgfx::RendererType::Count), all);
    return std::find(all, all + count, type) != all + count;
}

constexpr uint32_t kFewestViews = 4;                           // no draw needs more, with the copies before it

bool running = false;                                          // bgfx exists once in a process

}  // namespace

std::unique_ptr<Frame> Frame::start(const BgfxOptions& options, std::string& error) {
    std::unique_ptr<Frame> f(new Frame);
    f->window_ = options.window != nullptr || (options.external_init && options.width != 0);
    f->width_ = options.width;
    f->height_ = options.height;
    f->submit_ = options.submit_frame;
    f->submit_user_ = options.submit_user;
    if (!options.external_init) {
        if (running) return error = "a device exists already, and bgfx draws for one", nullptr;
        bgfx::Init init;
        if (options.renderer) {
            if (!renderer_named(options.renderer, init.type)) return error = std::string("no renderer is called ") + options.renderer, nullptr;
            if (!built_with(init.type)) return error = std::string("bgfx has no ") + options.renderer + " on this system", nullptr;
            init.fallback = false;                             // that one or none
        }
        f->callback_ = std::make_unique<Callback>();
        init.callback = f->callback_.get();
        f->reset_ = options.vsync ? BGFX_RESET_VSYNC : BGFX_RESET_NONE;
        init.reset = f->reset_;
        init.swapChain.nwh = options.window;
        init.swapChain.ndt = options.display;
        init.swapChain.width = options.window ? options.width : 0;
        init.swapChain.height = options.window ? options.height : 0;
        if (options.wayland) init.platformData.type = bgfx::NativeWindowHandleType::Wayland;
        if (options.single_threaded) bgfx::renderFrame();      // called before init, it says that no thread is wanted
        if (!bgfx::init(init)) return error = "bgfx did not start", nullptr;
        f->chain_ = init.swapChain;
        f->own_ = running = true;
    }
    const bgfx::Caps& caps = f->caps();
    f->first_ = std::min<uint32_t>(options.first_view, caps.limits.maxViews - kFewestViews);
    f->limit_ = std::clamp<uint32_t>(options.view_limit, kFewestViews, caps.limits.maxViews - f->first_);
    f->most_draws_ = caps.limits.maxDrawCalls / 4 * 3;         // the rest is for what an engine draws beside the console, and for what bgfx keeps to itself
    f->most_copies_ = caps.limits.maxBlits / 4 * 3;
    return f;
}

Frame::~Frame() {
    if (!own_) return;
    bgfx::shutdown();
    running = false;
}

void Frame::resize(uint32_t width, uint32_t height) {
    if (width == width_ && height == height_) return;
    width_ = width;
    height_ = height;
    if (!own_ || !window_ || width == 0 || height == 0) return;
    chain_.width = width;
    chain_.height = height;
    bgfx::reset(reset_, &chain_);
}

bgfx::ViewId Frame::next(const Target& target) {
    if (views_ >= limit_) flush();
    const bgfx::ViewId id = bgfx::ViewId(first_ + views_++);
    bgfx::setViewMode(id, bgfx::ViewMode::Sequential);
    bgfx::setViewRect(id, 0, 0, uint16_t(target.width), uint16_t(target.height));
    bgfx::setViewScissor(id);
    bgfx::setViewFrameBuffer(id, target.buffer);
    bgfx::setViewClear(id, BGFX_CLEAR_NONE);
    bgfx::setViewTransform(id, nullptr, nullptr);
    open_ = true;
    drawn_ = clears_ = false;
    view_ = id;
    target_ = target;
    return id;
}

bgfx::ViewId Frame::draws(const Target& target) {
    if (!open_ || target_.buffer.idx != target.buffer.idx || target_.width != target.width || target_.height != target.height) next(target);
    drawn_ = true;
    return view_;
}

bgfx::ViewId Frame::copies(const Target& target) {
    if (!open_ || drawn_ || clears_ || target_.buffer.idx != target.buffer.idx || target_.width != target.width || target_.height != target.height) next(target);
    return view_;
}

bgfx::ViewId Frame::clears(const Target& target, const Clear& clear) {
    const bgfx::ViewId id = next(target);
    bgfx::setViewClear(id, clear.what, clear.color, clear.depth, clear.stencil);
    clears_ = true;
    bgfx::touch(id);                                           // a view that nothing is drawn in would not clear
    ++draws_;
    return id;
}

bool Frame::make_room(uint32_t draws, uint32_t copies, uint32_t vertices, uint32_t indices, const bgfx::VertexLayout* layout) {
    auto fits = [&] {
        return draws_ + draws <= most_draws_ && copies_ + copies <= most_copies_ && views_ + kFewestViews <= limit_ && (!vertices || bgfx::getAvailTransientVertexBuffer(vertices, *layout) >= vertices) &&
               (!indices || bgfx::getAvailTransientIndexBuffer(indices, true) >= indices);
    };
    if (!fits()) {
        flush();
        if (!fits()) return false;
    }
    draws_ += draws;
    copies_ += copies;
    return true;
}

void Frame::begin() {
    ++now_;
    views_ = draws_ = copies_ = 0;
    open_ = false;
}

uint32_t Frame::flush() {
    const uint32_t number = bgfx::frame(BGFX_FRAME_FLUSH);
    begin();
    return number;
}

void Frame::finish() {
    if (submit_) submit_(submit_user_);
    else bgfx::frame();
    begin();
}

}  // namespace nue::legacy::raster::gpu
