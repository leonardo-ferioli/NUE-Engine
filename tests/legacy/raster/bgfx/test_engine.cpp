// The device inside an engine that has started bgfx itself (BgfxOptions::external_init): the scenes come out as they do alone, the engine's own view and the end of its frames stay the engine's, and when the
// device goes, bgfx is there as before and nothing of the device is left in it. The expected pictures are the CPU device's, the expected colour is the one that the engine clears with.
#include "raster/software_scenes.hpp"
#include "renderers.hpp"

#include <bgfx/bgfx.h>

using namespace raster_test;

namespace {

int renderers = 0;
constexpr uint32_t kOwnColor = 0x0A141E28;
constexpr uint8_t kOwnBytes[] = {0x0A, 0x14, 0x1E, 0x28};
constexpr bgfx::ViewId kOwnView = 0, kOwnCopy = 1, kFirstOfDevice = 40;

struct Handles {                                               // how much of bgfx is in use
    uint32_t textures, buffers, programs, shaders, uniforms;
    bool operator==(const Handles&) const = default;
};

struct Engine {
    bgfx::TextureHandle texture, copy;
    bgfx::FrameBufferHandle target;
    int frames = 0;                                            // that the device has asked for

    Engine() {
        const uint64_t clamp = BGFX_SAMPLER_UVW_CLAMP | BGFX_SAMPLER_POINT;
        texture = bgfx::createTexture2D(4, 4, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT | clamp);
        copy = bgfx::createTexture2D(4, 4, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK | clamp);
        target = bgfx::createFrameBuffer(1, &texture);
        bgfx::setViewFrameBuffer(kOwnView, target);
        bgfx::setViewRect(kOwnView, 0, 0, 4, 4);
        bgfx::setViewClear(kOwnView, BGFX_CLEAR_COLOR, kOwnColor);
    }
    ~Engine() {
        bgfx::destroy(target);
        bgfx::destroy(copy);
        bgfx::destroy(texture);
    }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    static void frame(void* user) {
        ++static_cast<Engine*>(user)->frames;
        bgfx::touch(kOwnView);
        bgfx::frame();
    }
    bool has_its_color() {
        bgfx::TextureRegion to, from;
        to.init(copy);
        from.init(texture);
        bgfx::blit(kOwnCopy, to, from);
        uint8_t pixels[4 * 4 * 4] = {};
        const uint32_t ready = bgfx::read(to, pixels);
        while (bgfx::frame() < ready) {}
        for (size_t n = 0; n < sizeof pixels; ++n) if (pixels[n] != kOwnBytes[n % 4]) return false;
        return true;
    }
    static Handles handles() {
        for (int n = 0; n < 3; ++n) bgfx::frame();             // what was destroyed goes when its frame is over
        const bgfx::Stats* s = bgfx::getStats();
        return {s->numTextures, s->numFrameBuffers, s->numPrograms, s->numShaders, s->numUniforms};
    }
};

struct Kind { const char* name; bgfx::RendererType::Enum type; };
constexpr Kind kKinds[] = {{"vulkan", bgfx::RendererType::Vulkan}, {"d3d12", bgfx::RendererType::Direct3D12}, {"d3d11", bgfx::RendererType::Direct3D11}, {"metal", bgfx::RendererType::Metal}, {"opengl", bgfx::RendererType::OpenGL}};

bool started(bgfx::RendererType::Enum type) {
    bgfx::RendererType::Enum all[bgfx::RendererType::Count];
    const uint8_t count = bgfx::getSupportedRenderers(uint8_t(bgfx::RendererType::Count), all);
    if (std::find(all, all + count, type) == all + count) return false;
    bgfx::Init init;
    init.type = type;
    init.fallback = false;
    init.swapChain.width = init.swapChain.height = 0;          // no window
    return bgfx::init(init);
}

}  // namespace

TEST_CASE(inside_an_engine) {
    without_a_display();
    for (const Kind& kind : kKinds) {
        if (!wanted(kind.name)) continue;
        if (!started(kind.type)) {
            std::printf("  %s: not on this machine\n", kind.name);
            continue;
        }
        std::printf("  %s\n", kind.name);
        ++renderers;
        {
            Engine engine;
            Engine::frame(&engine);
            const Handles before = Engine::handles();
            engine.frames = 0;

            BgfxOptions options;
            options.external_init = true;
            options.read_target = true;
            options.first_view = kFirstOfDevice;
            options.view_limit = 24;
            options.submit_frame = Engine::frame;
            options.submit_user = &engine;
            {
                const std::unique_ptr<Device> graphics = create_bgfx_device(options), software = create_software_device();
                CHECK(graphics != nullptr);
                if (graphics) {
                    int shown = 0;
                    const Texture picture = graphics->create_texture({kSceneSize, kSceneSize, 1, Format::rgba8, true});
                    for (const Scene& scene : all_scenes()) {
                        CHECK(alike((std::string(kind.name) + ", in an engine, " + scene.name).c_str(), Format::rgba8, kSceneSize, scene.draw(*graphics), scene.draw(*software), scene.steps));
                        graphics->present(picture, {});
                        ++shown;
                    }
                    CHECK_EQ(engine.frames, shown);            // one for each picture, and none for what the device sends off by itself
                    graphics->destroy(picture);
                }
            }
            CHECK(engine.has_its_color());
            const Handles after = Engine::handles();
            CHECK(after == before);
            if (!(after == before)) {
                std::printf("  textures %u, was %u; frame buffers %u, was %u; programs %u, was %u; shaders %u, was %u; uniforms %u, was %u\n", after.textures, before.textures, after.buffers, before.buffers, after.programs,
                            before.programs, after.shaders, before.shaders, after.uniforms, before.uniforms);
            }
        }
        bgfx::shutdown();
    }
}

TEST_MAIN_BEGIN
RUN(inside_an_engine);
if (renderers == 0) {
    std::printf("no renderer of bgfx starts here: skipped\n");
    status_ = 77;
}
TEST_MAIN_END
