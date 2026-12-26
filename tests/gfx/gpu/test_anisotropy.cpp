// The limit of anisotropic filtering (config gfx.anisotropy_limit): every mip of a texture has a colour of its own, and a quad squeezes it 64 to 1 in one direction and not at all in
// the other, so the colour tells which mip was read: log2(64 / anisotropy). Windowless (NUE_GFX_OFFSCREEN); a renderer that cannot start is skipped.
#include "nue_test.h"
#include "test_env.h"

#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>

#include "common/imgui/fs_ocornut_imgui.bin.h"
#include "common/imgui/vs_ocornut_imgui.bin.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace {

constexpr int kSize = 16;                                                  // of the target; the texture is 64 times as wide

const bgfx::EmbeddedShader kShaders[] = {BGFX_EMBEDDED_SHADER(vs_ocornut_imgui), BGFX_EMBEDDED_SHADER(fs_ocornut_imgui), BGFX_EMBEDDED_SHADER_END()};

struct Vertex { float x, y, u, v; uint32_t abgr; };

// The mip that the quad shows, in tenths; -1: the renderer is not available here.
int mip_shown(nue_renderer rend, bool anisotropic, int limit) {
    nue_config_set_int("gfx.anisotropy_limit", limit);
    nue_gfx_desc gd;
    NUE_STRUCT_INIT(&gd);
    gd.renderer = rend;
    gd.flags = NUE_GFX_OFFSCREEN | NUE_GFX_MAXANISOTROPY;
    gd.width = 64; gd.height = 64;
    nue_gfx g = nullptr;
    if (NUE_FAILED(nue_gfx_create(&gd, &g)) || !g) return -1;
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    const bgfx::ProgramHandle program = bgfx::createProgram(bgfx::createEmbeddedShader(kShaders, type, "vs_ocornut_imgui"), bgfx::createEmbeddedShader(kShaders, type, "fs_ocornut_imgui"), true);
    const bgfx::UniformHandle s_tex = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);

    constexpr uint16_t kWidth = kSize * 64;
    std::vector<uint8_t> bytes;                                            // mip n: red = 20 n
    for (int mip = 0, w = kWidth, h = kSize; ; ++mip, w = std::max(1, w / 2), h = std::max(1, h / 2)) {
        for (int i = 0; i < w * h; ++i) bytes.insert(bytes.end(), {uint8_t(20 * mip), 0, 0, 255});
        if (w == 1 && h == 1) break;
    }
    const uint32_t filter = anisotropic ? BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC : BGFX_SAMPLER_NONE;
    const bgfx::TextureHandle texture = bgfx::createTexture2D(kWidth, kSize, true, 1, bgfx::TextureFormat::RGBA8, filter | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
                                                              bgfx::copy(bytes.data(), uint32_t(bytes.size())));
    const bgfx::FrameBufferHandle rt = bgfx::createFrameBuffer(kSize, kSize, bgfx::TextureFormat::RGBA8);
    const bgfx::TextureHandle dst = bgfx::createTexture2D(kSize, kSize, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);

    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    const Vertex triangle[3] = {{0, 0, 0, 0, ~0u}, {2 * kSize, 0, 2, 0, ~0u}, {0, 2 * kSize, 0, 2, ~0u}};      // in pixels, y down
    const bgfx::VertexBufferHandle vb = bgfx::createVertexBuffer(bgfx::copy(triangle, sizeof triangle), layout);
    const float proj[16] = {2.0f / kSize, 0, 0, 0, 0, -2.0f / kSize, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};
    std::vector<uint8_t> pixels(size_t(kSize) * kSize * 4);
    for (int i = 0; i < 8; ++i) {
        bgfx::setViewFrameBuffer(1, rt);
        bgfx::setViewRect(1, 0, 0, kSize, kSize);
        bgfx::setViewTransform(1, nullptr, proj);
        bgfx::setTexture(0, s_tex, texture);
        bgfx::setVertexBuffer(0, vb);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
        bgfx::submit(1, program);
        if (i == 3) {
            bgfx::TextureRegion to, from;
            to.init(dst);
            from.init(bgfx::getTexture(rt));
            bgfx::blit(2, to, from);
            bgfx::read(to, pixels.data());
        }
        uint32_t f = 0;
        nue_gfx_present(g, &f);
    }
    bgfx::destroy(vb); bgfx::destroy(rt); bgfx::destroy(dst); bgfx::destroy(texture); bgfx::destroy(s_tex); bgfx::destroy(program);
    for (int i = 0; i < 2; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }
    nue_gfx_destroy(g);
    return pixels[(size_t(kSize) / 2 * kSize + kSize / 2) * 4] / 2;
}

void run_on(nue_renderer rend) {
    const int none = mip_shown(rend, false, 0);
    if (none < 0) { std::printf("  %s: not available here: skipped\n", nue_renderer_name(rend)); return; }
    const int all = mip_shown(rend, true, 0), four = mip_shown(rend, true, 4), two = mip_shown(rend, true, 2);
    std::printf("  %s: mip %.1f without anisotropic filtering, %.1f with it, %.1f with a limit of 4, %.1f with 2\n", nue_renderer_name(rend), none / 10.0, all / 10.0, four / 10.0, two / 10.0);
    CHECK(std::abs(none - 60) <= 5);                                       // log2(64)
    CHECK(std::abs(all - 20) <= 5);                                        // 16
    CHECK(std::abs(four - 40) <= 5);
    CHECK(std::abs(two - 50) <= 5);
}

}  // namespace

TEST_CASE(anisotropy_limit) {
    nue_test::Engine e;
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
    // the old name, for Vulkan
    nue_config_set_int("gfx.vk_max_anisotropy", 4);
    const int old_name = mip_shown(NUE_RENDERER_VULKAN, true, 0);
    CHECK(old_name < 0 || std::abs(old_name - 40) <= 5);
}

TEST_MAIN_BEGIN
    RUN(anisotropy_limit);
TEST_MAIN_END
