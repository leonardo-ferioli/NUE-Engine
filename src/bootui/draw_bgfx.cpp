// The rectangles of a frame through bgfx: one program, one white texel, triangle lists in transient vertex buffers.
//
// The shaders are bgfx's own pre-compiled "ocornut_imgui" pair (vs_/fs_ocornut_imgui.bin.h in third_party/nue_bgfx/bgfx/examples/common/imgui,
// BSD-2-Clause, see docs/THIRD_PARTY_GFX.md), the ones samples/hello_gfx uses: the .bin.h files carry the binaries for Direct3D 11/12, Vulkan,
// Metal, OpenGL and OpenGL ES, so nothing is compiled when the engine is built and the windows are the same code on every renderer.
// Vertex: float2 position (pixels), float2 uv, 4 x u8 colour; the shader multiplies texel * colour and uses bgfx's u_viewProj.
#include "draw.hpp"

#include <bgfx/bgfx.h>
#include <bgfx/embedded_shader.h>

#include "common/imgui/fs_ocornut_imgui.bin.h"
#include "common/imgui/vs_ocornut_imgui.bin.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace nue::bootui {

namespace {

const bgfx::EmbeddedShader kShaders[] = {
    BGFX_EMBEDDED_SHADER(vs_ocornut_imgui),
    BGFX_EMBEDDED_SHADER(fs_ocornut_imgui),
    BGFX_EMBEDDED_SHADER_END()
};

struct Vertex { float x, y, u, v; uint32_t abgr; };

const uint32_t kQuadsPerDraw = 8192;                    // 49152 vertices a draw

}  // namespace

struct Gpu {
    bgfx::VertexLayout layout;
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle white = BGFX_INVALID_HANDLE;
    uint32_t generation = 0;
    bool noop = false;
};

bool draw_available() { return true; }

namespace {

bool make(Gpu& g, uint32_t generation) {
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    g.noop = type == bgfx::RendererType::Noop;
    g.generation = generation;
    g.layout.begin().add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
            .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true).end();
    const bgfx::ShaderHandle vs = bgfx::createEmbeddedShader(kShaders, type, "vs_ocornut_imgui");
    const bgfx::ShaderHandle fs = bgfx::createEmbeddedShader(kShaders, type, "fs_ocornut_imgui");
    g.program = bgfx::createProgram(vs, fs, true);
    g.sampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);
    const uint32_t one = 0xffffffffu;
    g.white = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::RGBA8,
                                    BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT,
                                    bgfx::copy(&one, sizeof one));
    return g.noop || bgfx::isValid(g.program);
}

void forget(Gpu& g) {
    g.program = BGFX_INVALID_HANDLE;
    g.sampler = BGFX_INVALID_HANDLE;
    g.white = BGFX_INVALID_HANDLE;
}

void destroy(Gpu& g) {
    if (bgfx::isValid(g.white)) bgfx::destroy(g.white);
    if (bgfx::isValid(g.sampler)) bgfx::destroy(g.sampler);
    if (bgfx::isValid(g.program)) bgfx::destroy(g.program);
    forget(g);
}

}  // namespace

nue_result draw_frame(Gpu*& gpu, uint16_t view, int width, int height, uint32_t generation, uint32_t clear_rgba, const std::vector<Quad>& quads) {
    if (width <= 0 || height <= 0) return NUE_OK_NOOP;
    if (gpu && gpu->generation != generation) forget(*gpu);            // the device was made again: the old objects went with the old one
    if (!gpu) { gpu = new (std::nothrow) Gpu(); if (!gpu) return NUE_ERR_OUT_OF_MEMORY; }
    if (!gpu->noop && !bgfx::isValid(gpu->program) && !make(*gpu, generation)) { destroy(*gpu); return NUE_ERR_BACKEND; }

    const bgfx::ViewId id = bgfx::ViewId(view);
    bgfx::setViewMode(id, bgfx::ViewMode::Sequential);                 // later rectangles cover earlier ones
    bgfx::setViewClear(id, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, clear_rgba, 1.0f, 0);
    bgfx::setViewRect(id, 0, 0, uint16_t(std::min(width, 65535)), uint16_t(std::min(height, 65535)));
    const float proj[16] = {2.0f / float(width), 0, 0, 0, 0, -2.0f / float(height), 0, 0, 0, 0, 1, 0, -1, 1, 0, 1};     // pixels, origin top left, y down
    const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    bgfx::setViewTransform(id, identity, proj);
    bgfx::touch(id);

    for (size_t first = 0; first < quads.size(); first += kQuadsPerDraw) {
        const uint32_t count = uint32_t(std::min<size_t>(kQuadsPerDraw, quads.size() - first)), vertices = count * 6;
        if (bgfx::getAvailTransientVertexBuffer(vertices, gpu->layout) < vertices) return NUE_OK_PARTIAL;   // the frame's transient memory is used up
        bgfx::TransientVertexBuffer tvb;
        bgfx::allocTransientVertexBuffer(&tvb, vertices, gpu->layout);
        Vertex* v = reinterpret_cast<Vertex*>(tvb.data);
        for (uint32_t i = 0; i < count; ++i) {
            const Quad& q = quads[first + i];
            const uint32_t c = q.rgba, abgr = (c & 0xffu) << 24 | ((c >> 8) & 0xffu) << 16 | ((c >> 16) & 0xffu) << 8 | (c >> 24);
            const float x0 = q.x, y0 = q.y, x1 = q.x + q.w, y1 = q.y + q.h;
            const Vertex six[6] = {{x0, y0, 0, 0, abgr}, {x1, y0, 1, 0, abgr}, {x1, y1, 1, 1, abgr}, {x0, y0, 0, 0, abgr}, {x1, y1, 1, 1, abgr}, {x0, y1, 0, 1, abgr}};
            std::memcpy(v + i * 6, six, sizeof six);
        }
        bgfx::setVertexBuffer(0, &tvb);
        bgfx::setTexture(0, gpu->sampler, gpu->white);
        bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
        bgfx::submit(id, gpu->program);
    }
    return NUE_OK;
}

void draw_release(Gpu*& gpu, bool device_alive) {
    if (!gpu) return;
    if (device_alive) destroy(*gpu);
    delete gpu;
    gpu = nullptr;
}

}  // namespace nue::bootui
