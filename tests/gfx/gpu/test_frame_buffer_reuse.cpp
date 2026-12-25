// A frame buffer made, used and destroyed within a frame, while the render thread is late (docs/GFX.md "The bgfx patch"): its handle goes to the next frame buffer as soon as bgfx::frame has
// returned, before the renderer has started on the frame that used it. The render thread is really held (in the release callback of a texture's memory, which it runs before it draws) until
// the handle has been given away, so nothing here depends on timing. The view must keep the size of ITS frame buffer: the whole target is cleared (green, blue) and drawn on (red), not the corner the new one covers.
// Windowless (NUE_GFX_OFFSCREEN), nothing is shown; a renderer that cannot start is skipped. Shaders: bgfx's pre-compiled imgui pair, as in samples/hello_gfx.
#include "nue_test.h"
#include "test_env.h"

#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>

#include "common/imgui/fs_ocornut_imgui.bin.h"
#include "common/imgui/vs_ocornut_imgui.bin.h"

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr int kWidth = 64, kHeight = 32, kSmall = 8, kFrames = 24;

// Holds the render thread from "it runs the frame's resource commands" to open().
struct Gate {
    std::mutex m;
    std::condition_variable cv;
    std::thread::id api = std::this_thread::get_id();
    bool opened = false, passed = false, timed_out = false, same_thread = false;

    void hold() {
        std::unique_lock<std::mutex> lock(m);
        if (std::this_thread::get_id() == api) same_thread = true;         // no render thread: nothing to hold
        else timed_out = !cv.wait_for(lock, std::chrono::seconds(5), [&] { return opened; });
        passed = true;
        cv.notify_all();
    }
    void open() {
        std::lock_guard<std::mutex> lock(m);
        opened = true;
        cv.notify_all();
    }
};

const uint32_t kTexel = 0xffffffffu;
const bgfx::EmbeddedShader kShaders[] = {BGFX_EMBEDDED_SHADER(vs_ocornut_imgui), BGFX_EMBEDDED_SHADER(fs_ocornut_imgui), BGFX_EMBEDDED_SHADER_END()};
struct Vertex { float x, y, u, v; uint32_t abgr; };                        // position in pixels

void run_on(nue_renderer rend) {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;
    gd.flags = NUE_GFX_OFFSCREEN | NUE_GFX_DEBUG;
    gd.width = 64; gd.height = 64;
    nue_gfx g = nullptr;
    if (NUE_FAILED(nue_gfx_create(&gd, &g)) || !g) {
        std::printf("  %s: not available here (%s): skipped\n", nue_renderer_name(rend), nue_get_last_error_message());
        return;
    }
    const bgfx::TextureHandle target = bgfx::createTexture2D(kWidth, kHeight, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
    const bgfx::TextureHandle small = bgfx::createTexture2D(kSmall, kSmall, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
    const bgfx::TextureHandle dst = bgfx::createTexture2D(kWidth, kHeight, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    const bgfx::ProgramHandle program = bgfx::createProgram(bgfx::createEmbeddedShader(kShaders, type, "vs_ocornut_imgui"), bgfx::createEmbeddedShader(kShaders, type, "fs_ocornut_imgui"), true);
    CHECK(bgfx::isValid(program));
    const bgfx::UniformHandle s_tex = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
    const bgfx::TextureHandle white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&kTexel, 4));
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    auto present = [&] { uint32_t f = 0; nue_gfx_present(g, &f); return f; };
    for (int i = 0; i < 3; ++i) present();

    std::vector<uint8_t> pixels(size_t(kWidth) * kHeight * 4);
    int reused = 0, held = 0, wrong = 0, late = 0;
    for (int i = 0; i < kFrames; ++i) {
        Gate gate;
        const uint8_t level = uint8_t(40 + i * 8);
        const bgfx::FrameBufferHandle used = bgfx::createFrameBuffer(1, &target);
        bgfx::setViewFrameBuffer(1, used);
        bgfx::setViewRect(1, 0, 0, kWidth, kHeight);
        bgfx::setViewScissor(1, 0, 0, kWidth, kHeight);
        const float proj[16] = {2.0f / kWidth, 0, 0, 0, 0, -2.0f / kHeight, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};    // pixels, y down, to clip space
        bgfx::setViewTransform(1, nullptr, proj);
        bgfx::setViewClear(1, BGFX_CLEAR_COLOR, uint32_t(level) << 16 | uint32_t(level) << 8 | 0xffu);
        bgfx::TransientVertexBuffer tvb;
        bgfx::allocTransientVertexBuffer(&tvb, 6, layout);
        const float w = kWidth, h = kHeight;
        const uint32_t red = 0xff000000u | level;
        const Vertex quad[6] = {{0, 0, 0, 0, red}, {w, 0, 1, 0, red}, {0, h, 0, 1, red}, {w, 0, 1, 0, red}, {w, h, 1, 1, red}, {0, h, 0, 1, red}};
        std::memcpy(tvb.data, quad, sizeof quad);
        bgfx::setVertexBuffer(0, &tvb);
        bgfx::setTexture(0, s_tex, white);
        bgfx::setState(BGFX_STATE_WRITE_R);
        bgfx::submit(1, program);
        const bgfx::TextureHandle hold = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0,
                                                               bgfx::makeRef(&kTexel, 4, [](void*, void* user) { static_cast<Gate*>(user)->hold(); }, &gate));
        bgfx::TextureRegion to, from;
        to.init(dst);
        from.init(target);
        bgfx::blit(2, to, from);
        const uint32_t ready = bgfx::read(to, pixels.data());
        bgfx::destroy(used);
        present();                                                         // the render thread now has the frame and stops at the gate

        const bgfx::FrameBufferHandle next = bgfx::createFrameBuffer(1, &small);
        reused += next.idx == used.idx;
        gate.open();
        bgfx::setViewFrameBuffer(1, BGFX_INVALID_HANDLE);
        bgfx::destroy(next);
        bgfx::destroy(hold);
        for (int n = 0; n < 16 && present() < ready; ++n) {}
        present();
        {
            std::unique_lock<std::mutex> lock(gate.m);                     // the gate lives on this stack
            CHECK(gate.cv.wait_for(lock, std::chrono::seconds(10), [&] { return gate.passed; }));
            held += !gate.same_thread && !gate.timed_out;
            late += gate.timed_out;
        }
        bool ok = true;
        for (size_t p = 0; p < pixels.size(); p += 4) ok = ok && std::abs(pixels[p] - level) <= 1 && std::abs(pixels[p + 1] - level) <= 1 && std::abs(pixels[p + 2] - level) <= 1;
        if (!ok && !wrong++) std::printf("    frame %d: first pixel %u %u, last pixel %u %u (red: drawn, green: cleared), %u expected\n", i, pixels[0], pixels[1], pixels[pixels.size() - 4], pixels[pixels.size() - 3], level);
    }
    std::printf("  %s: %d frames, handle used again at once in %d, render thread held in %d, wrong pictures %d\n", nue_renderer_name(rend), kFrames, reused, held, wrong);
    CHECK_EQ(reused, kFrames);                                             // otherwise the test proves nothing
    CHECK_EQ(late, 0);
    CHECK_EQ(wrong, 0);

    bgfx::destroy(program); bgfx::destroy(s_tex); bgfx::destroy(white);
    bgfx::destroy(target); bgfx::destroy(small); bgfx::destroy(dst);
    for (int i = 0; i < 2; ++i) present();
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(frame_buffer_handle_is_used_again_while_the_render_thread_is_late) {
    nue_test::Engine e;
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
}

TEST_MAIN_BEGIN
    RUN(frame_buffer_handle_is_used_again_while_the_render_thread_is_late);
TEST_MAIN_END
