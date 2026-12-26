// What a draw keeps from the draw before (docs/GFX.md "Vulkan draw cost"): constants that were not set again, a vertex buffer shared by many meshes, programs and textures that
// change in between, a second view, a second frame. The same picture is expected from every renderer; on Vulkan the counters say that the work was really left out.
// Windowless (NUE_GFX_OFFSCREEN), nothing is shown; a renderer that cannot start is skipped. Shaders: bgfx's pre-compiled imgui pairs, as in samples/hello_gfx.
#include "nue_test.h"
#include "test_env.h"

#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>
#include <bgfx/nue_native.h>

#include "common/imgui/fs_imgui_image.bin.h"
#include "common/imgui/fs_ocornut_imgui.bin.h"
#include "common/imgui/vs_imgui_image.bin.h"
#include "common/imgui/vs_ocornut_imgui.bin.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace {

constexpr int kCells = 8, kCell = 8, kWidth = kCells * kCell;

const bgfx::EmbeddedShader kShaders[] = {
    BGFX_EMBEDDED_SHADER(vs_imgui_image), BGFX_EMBEDDED_SHADER(fs_imgui_image), BGFX_EMBEDDED_SHADER(vs_ocornut_imgui), BGFX_EMBEDDED_SHADER(fs_ocornut_imgui), BGFX_EMBEDDED_SHADER_END()
};

struct Vertex { float x, y, u, v; uint32_t abgr; };
struct Colour { int r, g, b, a; };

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
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    // image: alpha = 0.2 + 0.8 * u_imageLodEnabled.y, colour = texture (its constants are ONE vec4 uniform); plain: texture * vertex colour
    const bgfx::ProgramHandle image = bgfx::createProgram(bgfx::createEmbeddedShader(kShaders, type, "vs_imgui_image"), bgfx::createEmbeddedShader(kShaders, type, "fs_imgui_image"), true);
    const bgfx::ProgramHandle plain = bgfx::createProgram(bgfx::createEmbeddedShader(kShaders, type, "vs_ocornut_imgui"), bgfx::createEmbeddedShader(kShaders, type, "fs_ocornut_imgui"), true);
    CHECK(bgfx::isValid(image));
    CHECK(bgfx::isValid(plain));
    const bgfx::UniformHandle u_image = bgfx::createUniform("u_imageLodEnabled", bgfx::UniformType::Vec4);
    const bgfx::UniformHandle s_color = bgfx::createUniform("s_texColor", bgfx::UniformType::Sampler), s_tex = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
    const uint32_t white_texel = 0xffffffffu, green_texel = 0xff00ff00u;
    bgfx::TextureHandle white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&white_texel, 4));
    const bgfx::TextureHandle green = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::copy(&green_texel, 4));
    const bgfx::FrameBufferHandle rt = bgfx::createFrameBuffer(kWidth, kCell, bgfx::TextureFormat::RGBA8);
    const bgfx::TextureHandle dst = bgfx::createTexture2D(kWidth, kCell, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);

    // one vertex buffer for all: cells 0..6 are four vertices each and share the index buffer, the last cell is six vertices without indices
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    std::vector<Vertex> v;
    const uint16_t order[6] = {0, 1, 2, 1, 3, 2};
    for (int c = 0; c < kCells; ++c) {
        const float x = float(c * kCell), e = x + kCell, y = float(kCell);
        const Vertex quad[4] = {{x, 0, 0, 0, 0xff0000ffu}, {e, 0, 1, 0, 0xff0000ffu}, {x, y, 0, 1, 0xff0000ffu}, {e, y, 1, 1, 0xff0000ffu}};
        if (c < kCells - 1) v.insert(v.end(), quad, quad + 4);
        else for (uint16_t i : order) v.push_back(quad[i]);
    }
    const bgfx::DynamicVertexBufferHandle vb = bgfx::createDynamicVertexBuffer(uint32_t(v.size()), layout);
    const bgfx::DynamicIndexBufferHandle ib = bgfx::createDynamicIndexBuffer(6);
    bgfx::update(vb, 0, bgfx::copy(v.data(), uint32_t(v.size() * sizeof(Vertex))));
    bgfx::update(ib, 0, bgfx::copy(order, sizeof order));

    const float proj[16] = {2.0f / kWidth, 0, 0, 0, 0, -2.0f / kCell, 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};      // pixels, y down, to clip space
    auto draw = [&](bgfx::ViewId view, int cell, bgfx::ProgramHandle program, bgfx::TextureHandle texture, float enabled) {
        if (enabled >= 0) { const float value[4] = {0, enabled, 0, 0}; bgfx::setUniform(u_image, value); }
        bgfx::setTexture(0, program.idx == image.idx ? s_color : s_tex, texture);
        if (cell < kCells - 1) { bgfx::setVertexBuffer(0, vb, uint32_t(cell * 4), 4); bgfx::setIndexBuffer(ib); }
        else bgfx::setVertexBuffer(0, vb, uint32_t(cell * 4), 6);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
        bgfx::submit(view, program);
    };
    std::vector<uint8_t> first(size_t(kWidth) * kCell * 4), second(first.size());
    bgfx::nue::DrawStats stats = {};
    auto frame = [&](bool set, uint8_t* pixels) {
        const float none = -1;
        for (bgfx::ViewId view = 1; view <= 2; ++view) {
            bgfx::setViewFrameBuffer(view, rt);
            bgfx::setViewRect(view, 0, 0, kWidth, kCell);
            bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
            bgfx::setViewTransform(view, nullptr, proj);
            bgfx::setViewClear(view, view == 1 ? BGFX_CLEAR_COLOR : BGFX_CLEAR_NONE, 0x000000ffu);
        }
        draw(1, 0, image, white, set ? 1.0f : none);
        draw(1, 1, image, white, none);
        draw(1, 2, image, white, set ? 0.0f : none);
        draw(1, 3, plain, white, none);                                    // another program in between; it knows nothing of the uniform
        draw(1, 4, image, white, none);
        draw(1, 5, image, white, set ? 0.5f : none);
        draw(2, 6, image, white, none);                                    // another view
        draw(2, 7, image, green, none);                                    // another texture, no index buffer, first vertex 28
        if (pixels) {
            bgfx::TextureRegion to, from;
            to.init(dst);
            from.init(bgfx::getTexture(rt));
            bgfx::blit(3, to, from);
            bgfx::read(to, pixels);
        }
        uint32_t f = 0;
        nue_gfx_present(g, &f);
    };
    for (int i = 0; i < 3; ++i) frame(true, nullptr);
    frame(true, first.data());
    for (int i = 0; i < 12; ++i) frame(true, nullptr);                     // enough for the constants to have been in every buffer they are written to in turns
    bgfx::nue::getDrawStats(&stats);                                       // of a frame like these
    frame(false, second.data());                                           // nothing set in the whole frame: the value of the last draw of the frame before holds
    for (int i = 0; i < 8; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }

    auto check = [&](const char* name, const std::vector<uint8_t>& pixels, const Colour* want) {
        std::printf("  %s, %s:", nue_renderer_name(rend), name);
        bool ok = true;
        for (int c = 0; c < kCells; ++c) {
            const uint8_t* p = pixels.data() + (size_t(kCell / 2) * kWidth + size_t(c) * kCell + kCell / 2) * 4;
            std::printf(" %02x%02x%02x%02x", p[0], p[1], p[2], p[3]);
            ok = ok && std::abs(p[0] - want[c].r) <= 1 && std::abs(p[1] - want[c].g) <= 1 && std::abs(p[2] - want[c].b) <= 1 && std::abs(p[3] - want[c].a) <= 1;
        }
        std::printf("\n");
        CHECK(ok);
    };
    const Colour want_first[kCells] = {{255, 255, 255, 255}, {255, 255, 255, 255}, {255, 255, 255, 51}, {255, 0, 0, 255}, {255, 255, 255, 51}, {255, 255, 255, 153}, {255, 255, 255, 153}, {0, 255, 0, 153}};
    const Colour want_second[kCells] = {{255, 255, 255, 153}, {255, 255, 255, 153}, {255, 255, 255, 153}, {255, 0, 0, 255}, {255, 255, 255, 153}, {255, 255, 255, 153}, {255, 255, 255, 153}, {0, 255, 0, 153}};
    check("constants set by some draws", first, want_first);
    check("constants set by none", second, want_second);
    if (rend == NUE_RENDERER_VULKAN) {
        std::printf("    draw work of a frame: %u blocks of constants written, %u used again, %u descriptor sets made, %u bound, %u vertex buffer binds, %u pipeline binds\n",
                    stats.uniformBlocks, stats.uniformBlocksReused, stats.setsCreated, stats.setBinds, stats.vertexBinds, stats.pipelineBinds);
        CHECK_EQ(stats.uniformBlocksReused, 4u);                           // the fragment constants of cells 1, 4, 6 and 7
        CHECK_EQ(stats.vertexBinds, 2u);                                   // once per view: the first vertex is in the draw call
        CHECK_EQ(stats.setsCreated, 0u);                                   // image with white, plain with white, image with green: all from earlier frames
    }

    // Another texture with the handle of a destroyed one: a descriptor set kept from an earlier frame would show the old one.
    {
        const Colour colours[3] = {{0, 0, 255, 255}, {255, 255, 0, 255}, {255, 255, 255, 255}};
        int reused = 0;
        for (const Colour& c : colours) {
            const uint16_t old = white.idx;
            bgfx::destroy(white);
            for (int i = 0; i < 2; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }      // the handle is free after a frame
            const uint8_t bytes[4] = {uint8_t(c.r), uint8_t(c.g), uint8_t(c.b), uint8_t(c.a)};
            white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_NONE, bgfx::copy(bytes, sizeof bytes));
            reused += white.idx == old;
            std::vector<uint8_t> pixels(first.size());
            for (int i = 0; i < 8; ++i) frame(true, nullptr);
            frame(true, pixels.data());
            for (int i = 0; i < 8; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }
            Colour want[kCells];
            std::copy(want_first, want_first + kCells, want);
            for (int n : {0, 1, 2, 4, 5, 6}) want[n] = {c.r, c.g, c.b, want_first[n].a};
            want[3].r = c.r;                                               // times the red of the vertices
            check("a new texture in the place of an old one", pixels, want);
        }
        std::printf("    %d of 3 new textures have the handle of the old one\n", reused);
    }

    // Depth bias: each cell is drawn white with one bias and then green with another, at the same depth: green shows where its bias is the smaller one. The values are others in every
    // frame, as in a game that computes them per object: on Vulkan that must not make pipelines (one with bias and one without are enough).
    {
        const bgfx::TextureHandle targets[2] = {bgfx::createTexture2D(kWidth, kCell, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT),
                                                bgfx::createTexture2D(kWidth, kCell, false, 1, bgfx::TextureFormat::D32F, BGFX_TEXTURE_RT_WRITE_ONLY)};
        const bgfx::FrameBufferHandle deep = bgfx::createFrameBuffer(2, targets, true);
        CHECK(bgfx::isValid(deep));
        const int bias[kCells][2] = {{0, 0}, {0, -1}, {-1, -2}, {-2, -1}, {-1, 0}, {1, 0}, {0, 1}, {3, 2}};
        float half[16];
        std::copy(proj, proj + 16, half);
        half[14] = 0.5f;                                                   // the depth of everything
        uint32_t made = 0;
        std::vector<uint8_t> pixels(first.size());
        for (int i = 0; i < 12; ++i) {
            bgfx::setViewFrameBuffer(1, deep);
            bgfx::setViewRect(1, 0, 0, kWidth, kCell);
            bgfx::setViewMode(1, bgfx::ViewMode::Sequential);
            bgfx::setViewTransform(1, nullptr, half);
            bgfx::setViewClear(1, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000ffu, 1.0f);
            for (int n = 0; n < kCells * 2; ++n) {
                const int cell = n / 2, b = bias[cell][n % 2] * (1000 + 10 * i);
                const float value[4] = {0, 1, 0, 0};
                bgfx::setUniform(u_image, value);
                bgfx::setTexture(0, s_color, n % 2 ? green : white);
                if (cell < kCells - 1) { bgfx::setVertexBuffer(0, vb, uint32_t(cell * 4), 4); bgfx::setIndexBuffer(ib); }
                else bgfx::setVertexBuffer(0, vb, uint32_t(cell * 4), 6);
                if (b != 0) bgfx::setDepthControl(b, 0.0f);
                bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LESS);
                bgfx::submit(1, image);
            }
            if (i == 11) {
                bgfx::TextureRegion to, from;
                to.init(dst);
                from.init(targets[0]);
                bgfx::blit(3, to, from);
                bgfx::read(to, pixels.data());
            }
            uint32_t f = 0;
            nue_gfx_present(g, &f);
            bgfx::nue::getDrawStats(&stats);
            if (i >= 6) made += stats.pipelinesCreated;
        }
        for (int i = 0; i < 8; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }
        const Colour w = {255, 255, 255, 255}, n = {0, 255, 0, 255};
        const Colour want_bias[kCells] = {w, n, n, w, w, n, w, n};
        check("depth bias", pixels, want_bias);
        if (rend == NUE_RENDERER_VULKAN) {
            std::printf("    depth bias set %u times in a frame, %u pipelines made after the first frames\n", stats.depthBiasSets, made);
            CHECK_EQ(stats.depthBiasSets, 7u);                             // where the value differs from the draw before or the pipeline does
            CHECK_EQ(made, 0u);
        }
        bgfx::destroy(deep);
    }

    for (bgfx::TextureHandle t : {white, green, dst}) bgfx::destroy(t);
    for (bgfx::UniformHandle u : {u_image, s_color, s_tex}) bgfx::destroy(u);
    bgfx::destroy(rt); bgfx::destroy(vb); bgfx::destroy(ib); bgfx::destroy(image); bgfx::destroy(plain);
    for (int i = 0; i < 2; ++i) { uint32_t f = 0; nue_gfx_present(g, &f); }
    nue_gfx_destroy(g);
}

}  // namespace

TEST_CASE(draw_state_is_kept) {
    nue_test::Engine e;
    nue_config_set_int("gfx.stats_interval", 4);                           // the draw work line of the log, exercised here
    run_on(NUE_RENDERER_D3D11);
    run_on(NUE_RENDERER_D3D12);
    run_on(NUE_RENDERER_VULKAN);
    run_on(NUE_RENDERER_VULKAN);                                           // again in the same process: nothing remembered from the first device may be used
}

TEST_MAIN_BEGIN
    RUN(draw_state_is_kept);
TEST_MAIN_END
