// Transient textures (bgfx::allocTransientTexture2D) drawn with: they share memory, and the renderer gives one another image when its place in that memory changes. What was kept from
// earlier frames for a draw with it (docs/GFX.md "Vulkan draw cost": descriptor sets) must not show the image of before.
// Windowless (NUE_GFX_OFFSCREEN); a renderer that cannot start is skipped.
#include "nue_test.h"
#include "test_env.h"

#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>

#include "common/imgui/fs_ocornut_imgui.bin.h"
#include "common/imgui/vs_ocornut_imgui.bin.h"

#include <cstdlib>
#include <vector>

namespace {

constexpr int kMost = 4, kCell = 8, kWidth = kMost * kCell, kFrames = 48;

const bgfx::EmbeddedShader kShaders[] = {BGFX_EMBEDDED_SHADER(vs_ocornut_imgui), BGFX_EMBEDDED_SHADER(fs_ocornut_imgui), BGFX_EMBEDDED_SHADER_END()};

struct Vertex { float x, y, u, v; uint32_t abgr; };

void run_on(nue_renderer rend) {
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;
    gd.flags = NUE_GFX_OFFSCREEN;
    gd.width = 64; gd.height = 64;
    nue_gfx g = nullptr;
    if (NUE_FAILED(nue_gfx_create(&gd, &g)) || !g) {
        std::printf("  %s: not available here: skipped\n", nue_renderer_name(rend));
        return;
    }
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    const bgfx::ProgramHandle program = bgfx::createProgram(bgfx::createEmbeddedShader(kShaders, type, "vs_ocornut_imgui"), bgfx::createEmbeddedShader(kShaders, type, "fs_ocornut_imgui"), true);
    CHECK(bgfx::isValid(program));
    const bgfx::UniformHandle s_tex = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
    const bgfx::FrameBufferHandle rt = bgfx::createFrameBuffer(kWidth, kCell, bgfx::TextureFormat::RGBA8);
    const bgfx::TextureHandle dst = bgfx::createTexture2D(kWidth, kCell, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    std::vector<Vertex> v;
    for (int c = 0; c < kMost; ++c) {
        const float x = float(c * kCell), e = x + kCell, y = float(kCell);
        const Vertex quad[4] = {{x, 0, 0, 0, 0xffffffffu}, {e, 0, 1, 0, 0xffffffffu}, {x, y, 0, 1, 0xffffffffu}, {e, y, 1, 1, 0xffffffffu}};
        for (int i : {0, 1, 2, 1, 3, 2}) v.push_back(quad[i]);
    }
    const bgfx::VertexBufferHandle vb = bgfx::createVertexBuffer(bgfx::copy(v.data(), uint32_t(v.size() * sizeof(Vertex))), layout);
    const float proj[16] = {2.0f / kWidth, 0, 0, 0, 0, -2.0f / kCell, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};
    const bgfx::ViewId last = kMost + 1;                                   // the views before it clear one texture each

    std::vector<std::vector<uint8_t>> pictures(kFrames, std::vector<uint8_t>(size_t(kWidth) * kCell * 4));
    auto colour = [](int frame, int n) { return uint32_t((frame * 5 + n * 60) % 256) << 24 | uint32_t((frame * 37) % 256) << 16 | uint32_t(n * 80) << 8 | 0xffu; };      // rgba
    // One more every 12 frames, larger than the others: the renderer places the largest first, so each of the others moves and gets another image, after frames enough for its draws
    // to have been kept.
    auto count = [](int frame) { return 1 + frame / (kFrames / kMost); };
    auto size = [](int n) { return uint16_t(128 + 64 * n); };
    for (int f = 0; f < kFrames; ++f) {
        const int n = count(f);
        bgfx::TextureHandle textures[kMost];
        for (int i = 0; i < n; ++i) textures[i] = bgfx::allocTransientTexture2D(size(i), size(i), false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
        for (int i = 0; i < n; ++i) {
            const int view = f % 3 == 1 ? n - 1 - i : i;
            bgfx::setViewFrameBuffer(bgfx::ViewId(view), bgfx::allocTransientFrameBuffer(1, &textures[i]));
            bgfx::setViewRect(bgfx::ViewId(view), 0, 0, size(i), size(i));
            bgfx::setViewClear(bgfx::ViewId(view), BGFX_CLEAR_COLOR, colour(f, i));
            bgfx::touch(bgfx::ViewId(view));
        }
        bgfx::setViewFrameBuffer(last, rt);
        bgfx::setViewRect(last, 0, 0, kWidth, kCell);
        bgfx::setViewMode(last, bgfx::ViewMode::Sequential);
        bgfx::setViewClear(last, BGFX_CLEAR_COLOR, 0x000000ffu);
        bgfx::setViewTransform(last, nullptr, proj);
        for (int i = 0; i < n; ++i) {
            bgfx::setTexture(0, s_tex, textures[i]);
            bgfx::setVertexBuffer(0, vb, uint32_t(i * 6), 6);
            bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
            bgfx::submit(last, program);
        }
        bgfx::TextureRegion to, from;
        to.init(dst);
        from.init(bgfx::getTexture(rt));
        bgfx::blit(last + 1, to, from);
        bgfx::read(to, pictures[size_t(f)].data());
        uint32_t frame = 0;
        nue_gfx_present(g, &frame);
        for (int i = 0; i < kMost; ++i) bgfx::setViewFrameBuffer(bgfx::ViewId(i), BGFX_INVALID_HANDLE);
    }
    for (int i = 0; i < 6; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }

    int wrong = 0;
    for (int f = 0; f < kFrames; ++f) {
        for (int i = 0; i < count(f); ++i) {
            const uint8_t* p = pictures[size_t(f)].data() + (size_t(kCell / 2) * kWidth + size_t(i) * kCell + kCell / 2) * 4;
            const uint32_t want = colour(f, i);
            for (int c = 0; c < 4; ++c) {
                if (std::abs(int(p[c]) - int(want >> (24 - 8 * c) & 0xff)) <= 1) continue;
                if (++wrong <= 4) std::printf("    frame %d, texture %d: %02x%02x%02x%02x, not %08x\n", f, i, p[0], p[1], p[2], p[3], want);
                break;
            }
        }
    }
    std::printf("  %s: %d frames, %d wrong cells\n", nue_renderer_name(rend), kFrames, wrong);
    CHECK_EQ(wrong, 0);
    bgfx::destroy(vb);
    bgfx::destroy(dst);
    bgfx::destroy(rt);
    bgfx::destroy(s_tex);
    bgfx::destroy(program);
    { uint32_t f = 0; nue_gfx_present(g, &f); }
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(a_transient_texture_that_moves) {
    nue_test::Engine e;
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
}

TEST_MAIN_BEGIN
    RUN(a_transient_texture_that_moves);
TEST_MAIN_END
