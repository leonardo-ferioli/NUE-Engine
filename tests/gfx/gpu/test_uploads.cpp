// Uploads of every size: frames that send nothing, a little, or many times what the renderer keeps for uploads (docs/GFX.md "Memory of the Vulkan renderer": that memory grows and
// shrinks while frames are in flight). What arrives is read back. Windowless (NUE_GFX_OFFSCREEN); a renderer that cannot start is skipped.
#include "nue_test.h"
#include "test_env.h"

#include <bgfx/bgfx.h>

#include <cstring>
#include <vector>

namespace {

constexpr uint16_t kSize = 1024;                                           // 4 MB each
constexpr int kTextures = 12;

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
    bgfx::TextureHandle textures[kTextures];
    for (bgfx::TextureHandle& t : textures) t = bgfx::createTexture2D(kSize, kSize, false, 1, bgfx::TextureFormat::RGBA8);
    const bgfx::TextureHandle dst = bgfx::createTexture2D(kTextures, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);

    auto idle = [&](int frames) { for (int i = 0; i < frames; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); } };
    uint32_t now[kTextures] = {}, value = 0;
    int wrong = 0;
    // how many textures a frame sends, and how many frames without any follow (more than 3 * 128: the memory has shrunk again)
    const int steps[][2] = {{1, 0}, {1, 0}, {kTextures, 0}, {kTextures, 0}, {2, 0}, {5, 0}, {kTextures, 400}, {1, 0}, {3, 0}, {kTextures, 0}, {kTextures, 0}, {1, 400}, {4, 0}};
    for (const auto& step : steps) {
        for (int i = 0; i < step[0]; ++i) {
            now[i] = ++value * 0x01030507u;
            const bgfx::Memory* m = bgfx::alloc(uint32_t(kSize) * kSize * 4);
            for (uint32_t n = 0; n < m->size; n += 4) std::memcpy(m->data + n, &now[i], 4);
            bgfx::updateTexture2D(textures[i], 0, 0, 0, 0, kSize, kSize, m);
        }
        uint32_t texels[kTextures] = {};
        for (int i = 0; i < kTextures; ++i) {
            bgfx::TextureRegion to, from;
            to.init(dst, uint16_t(i), 0, 1, 1);
            from.init(textures[i], kSize - 1, kSize - 1, 1, 1);            // the end of what was sent
            bgfx::blit(1, to, from);
        }
        bgfx::TextureRegion all;
        all.init(dst);
        bgfx::read(all, texels);
        idle(5);
        for (int i = 0; i < kTextures; ++i) wrong += now[i] != 0 && texels[i] != now[i];
        idle(step[1]);
    }
    std::printf("  %s: %u textures of 4 MB sent, %d wrong texels\n", nue_renderer_name(rend), value, wrong);
    CHECK_EQ(wrong, 0);
    for (bgfx::TextureHandle t : textures) bgfx::destroy(t);
    bgfx::destroy(dst);
    idle(2);
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(uploads_of_every_size) {
    nue_test::Engine e;
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
}

TEST_MAIN_BEGIN
    RUN(uploads_of_every_size);
TEST_MAIN_END
