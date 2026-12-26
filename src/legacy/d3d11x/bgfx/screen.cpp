#include "nue_legacy/d3d11x/bgfx_screen.hpp"
#include "imgui/fs_imgui_image.bin.h"      // bgfx's own shaders for showing a texture: they come compiled with it
#include "imgui/vs_imgui_image.bin.h"
#include <bgfx/embedded_shader.h>
#include <bgfx/nue_d3d.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <vector>

namespace nue::d3d11x {

namespace d3d = bgfx::nue::d3d;

void prepare_bgfx(bool validation) {
    d3d::Options o;
    o.robustBuffers = true;                 // reads past the end of a buffer give zeros, as in Direct3D 11
    o.validation = validation;
    d3d::setOptions(o);
}

// The title's pictures are copied into two textures of the screen, in turn. Theirs is a lifetime this file decides, and bgfx keeps an image it was given by somebody
// else in a list until its handle is gone; the title's image can go at any moment.
struct Picture {
    d3d::Texture* texture = nullptr;
    d3d::TextureDesc desc;
    bgfx::TextureHandle handle = BGFX_INVALID_HANDLE;
};

struct BgfxScreen::Impl {
    std::function<void()> frame;
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE, lod = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    d3d::CommandList* list = nullptr;       // of the title's thread

    std::mutex mutex;
    std::condition_variable arrived, taken;
    std::array<Picture, 2> pictures;
    std::vector<Picture> old;               // of another size: bgfx's thread destroys them
    uint32_t next = 0;                      // the one that is written
    bool waiting = false, closed = false;   // waiting: the other one was not shown yet

    bool fit(const d3d::TextureDesc& image);
    bool open_handles();                    // true: some are new
    void retire();
    void draw(const Picture& p, uint32_t width, uint32_t height);
};

bool BgfxScreen::Impl::fit(const d3d::TextureDesc& image) {
    const d3d::TextureDesc& now = pictures[0].desc;
    if (pictures[0].texture && now.width == image.width && now.height == image.height && now.format == image.format) return true;
    for (Picture& p : pictures) {
        if (p.texture) old.push_back(p);
        p = {};
        p.desc.dim = d3d::Dim::Tex2D; p.desc.format = image.format; p.desc.width = image.width; p.desc.height = image.height;
        p.desc.depth = p.desc.layers = p.desc.mips = p.desc.samples = 1;
        p.desc.flags = d3d::TextureFlag::Sampled | d3d::TextureFlag::Shared;
        p.texture = d3d::createTexture(p.desc);
    }
    return pictures[0].texture && pictures[1].texture;
}
bool BgfxScreen::Impl::open_handles() {
    bool fresh = false;
    for (Picture& p : pictures)
        if (p.texture && !bgfx::isValid(p.handle)) { p.handle = d3d::getBgfxTexture(p.texture); fresh = true; }
    return fresh;
}
void BgfxScreen::Impl::retire() {
    for (Picture& p : old) {
        if (bgfx::isValid(p.handle)) bgfx::destroy(p.handle);
        d3d::destroy(p.texture);            // Shared textures outlive the frames bgfx may still draw with them
    }
    old.clear();
}

static const bgfx::EmbeddedShader kShaders[] = {BGFX_EMBEDDED_SHADER(vs_imgui_image), BGFX_EMBEDDED_SHADER(fs_imgui_image), BGFX_EMBEDDED_SHADER_END()};

BgfxScreen::BgfxScreen() : impl_(new Impl) {}
std::unique_ptr<BgfxScreen> BgfxScreen::create(std::function<void()> frame, std::string* why) {
    const auto fail = [&](const char* text) { if (why) *why = text; return nullptr; };
    if (!d3d::getCaps().supported) return fail(d3d::getCaps().reason);
    if (bgfx::getCaps()->supported & BGFX_CAPS_RENDERER_MULTITHREADED) return fail("bgfx has to render on the thread that calls it (NUE_GFX_SINGLE_THREADED)");
    std::unique_ptr<BgfxScreen> s(new BgfxScreen);
    Impl& i = *s->impl_;
    i.frame = frame ? std::move(frame) : [] { bgfx::frame(); };
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    i.program = bgfx::createProgram(bgfx::createEmbeddedShader(kShaders, type, "vs_imgui_image"), bgfx::createEmbeddedShader(kShaders, type, "fs_imgui_image"), true);
    i.sampler = bgfx::createUniform("s_texColor", bgfx::UniformType::Sampler);
    i.lod = bgfx::createUniform("u_imageLodEnabled", bgfx::UniformType::Vec4);
    i.layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    i.list = d3d::createCommandList("screen");
    if (!bgfx::isValid(i.program) || !i.list) return fail("the shaders for the window were not accepted");
    return s;
}
BgfxScreen::~BgfxScreen() {
    close();
    Impl& i = *impl_;
    for (Picture& p : i.pictures) if (p.texture) i.old.push_back(p);
    for (Picture& p : i.old) { if (bgfx::isValid(p.handle)) bgfx::destroy(p.handle); p.handle = BGFX_INVALID_HANDLE; }
    if (bgfx::isValid(i.program)) bgfx::destroy(i.program);
    if (bgfx::isValid(i.sampler)) bgfx::destroy(i.sampler);
    if (bgfx::isValid(i.lod)) bgfx::destroy(i.lod);
    for (int n = 0; n < 2 && i.frame; ++n) i.frame();        // bgfx lets go of the images before they are destroyed
    i.retire();
    if (i.list) d3d::destroy(i.list);
}

std::function<void(d3d::Texture*, uint32_t)> BgfxScreen::sink() {
    return [this](d3d::Texture* image, uint32_t) {
        Impl& i = *impl_;
        std::unique_lock lock(i.mutex);
        i.taken.wait(lock, [&] { return !i.waiting || i.closed; });
        if (i.closed || !image) return;
        d3d::TextureDesc d;
        d3d::getDesc(image, &d);
        if (!i.fit(d)) return;
        d3d::begin(i.list);
        d3d::copyTexture(i.list, i.pictures[i.next].texture, 0, 0, 0, 0, image, 0);
        d3d::end(i.list);
        d3d::submit(i.list);
        i.next ^= 1;
        i.waiting = true;
        i.arrived.notify_one();
    };
}
void BgfxScreen::close() {
    std::lock_guard lock(impl_->mutex);
    impl_->closed = true; impl_->waiting = false;
    impl_->taken.notify_all(); impl_->arrived.notify_all();
}

bool BgfxScreen::show(int32_t wait_ms, uint32_t width, uint32_t height) {
    Impl& i = *impl_;
    std::unique_lock lock(i.mutex);
    i.retire();
    if (!i.arrived.wait_for(lock, std::chrono::milliseconds(wait_ms), [&] { return i.waiting || i.closed; }) || !i.waiting) return false;
    const bool fresh = i.open_handles();
    const Picture p = i.pictures[i.next ^ 1];                // the title writes the other one meanwhile
    i.waiting = false;
    i.taken.notify_one();
    lock.unlock();
    if (!width || !height || !bgfx::isValid(p.handle)) return true;
    if (fresh) i.frame();                                    // bgfx makes an image readable at the start of a frame, not in the one that brings it
    i.draw(p, width, height);
    return true;
}

void BgfxScreen::Impl::draw(const Picture& p, uint32_t width, uint32_t height) {
    const d3d::TextureDesc& d = p.desc;
    const double scale = std::min(double(width) / d.width, double(height) / d.height);
    const uint32_t w = std::max(1u, uint32_t(d.width * scale + 0.5)), h = std::max(1u, uint32_t(d.height * scale + 0.5));
    static constexpr float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, kLod[4] = {0, 1, 0, 0};
    constexpr bgfx::ViewId kBars = 0, kPicture = 1;

    bgfx::setViewRect(kBars, 0, 0, uint16_t(width), uint16_t(height));
    bgfx::setViewClear(kBars, BGFX_CLEAR_COLOR, 0x000000ff);
    bgfx::touch(kBars);
    bgfx::TransientVertexBuffer v;
    if (bgfx::getAvailTransientVertexBuffer(3, layout) == 3) {
        static constexpr float kTriangle[3][4] = {{-1, 1, 0, 0}, {3, 1, 2, 0}, {-1, -3, 0, 2}};       // x, y, u, v: covers the view
        bgfx::allocTransientVertexBuffer(&v, 3, layout);
        std::copy_n(&kTriangle[0][0], 12, reinterpret_cast<float*>(v.data));
        bgfx::setViewRect(kPicture, uint16_t((width - w) / 2), uint16_t((height - h) / 2), uint16_t(w), uint16_t(h));
        bgfx::setViewTransform(kPicture, kIdentity, kIdentity);
        bgfx::setVertexBuffer(0, &v);
        bgfx::setUniform(lod, kLod);
        // The numbers of the picture go to the window as they are; pixels stay sharp when the sizes agree.
        bgfx::setTexture(0, sampler, p.handle, BGFX_SAMPLER_UVW_CLAMP | (w == d.width && h == d.height ? uint32_t(BGFX_SAMPLER_POINT) : 0u));
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
        bgfx::submit(kPicture, program);
    }
    frame();
}

}  // namespace nue::d3d11x
