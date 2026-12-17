// SGSR2: Qualcomm Snapdragon Game Super Resolution 2 (temporal), the 2-pass fragment variant Qualcomm recommends for mobile (snapdragon-gsr
// d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e, BSD-3-Clause, THIRD_PARTY_NOTICES.md). Shaders: shaders/fs_sgsr2_convert.sc (motion + depth clip at the render
// size) and shaders/fs_sgsr2_upscale.sc (upsample, history clamp and blend at the output size, which is next frame's history); this file is the host side of
// Qualcomm's sample (adreno-gpu-vulkan-code-sample-framework samples/sgsr2 sgsr2_context_frag.cpp): uniforms, two history targets ping-ponged, then a copy
// of the result into the caller's target at output_x / output_y.
//
// Inputs (nue_upscale_inputs): colour (LDR), depth (0 = near, or 1 = near with NUE_UPSCALE_INVERTED_DEPTH), motion vectors in render pixels (current minus
// previous position; required: Qualcomm's fallback that reprojects depth with camera matrices is not used), jitter as nue_upscale_get_jitter gives it (Halton
// 2,3 - 0.5, the same sequence as Qualcomm's sample), fov for the depth-clip scale. Fragment shaders only, so every bgfx renderer with texelFetch: D3D11/12,
// Vulkan, Metal, OpenGL 3.3+, GLES 3. Views 240 (convert), 241 (upscale), 242 (copy); docs/GFX.md section 10 reserves 240..247 for the upscaler, one per frame.
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "probe_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#if defined(NUE_HAS_GFX)
#include <bgfx/bgfx.h>

#include "shaders/generated/vs_upscale.bin.h"
#include "shaders/generated/fs_bilinear.bin.h"
#include "shaders/generated/fs_sgsr2_convert.bin.h"
#include "shaders/generated/fs_sgsr2_upscale.bin.h"
#endif

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp

namespace {

constexpr uint32_t kSgsr2Renderers = (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN) | (1u << NUE_RENDERER_METAL) |
                                     (1u << NUE_RENDERER_OPENGL) | (1u << NUE_RENDERER_GLES);

void sgsr2_probe(nue_gfx gfx, nue_upscaler_info* info) {
    // temporal inputs without exposure or reactive mask; LDR only (Qualcomm's history clamp works in 0..1 colour)
    info->caps = kTemporalCaps & ~(NUE_UPSCALE_CAP_HDR | NUE_UPSCALE_CAP_NEEDS_EXPOSURE | NUE_UPSCALE_CAP_REACTIVE_MASK);
    info->renderers = kSgsr2Renderers;
    info->max_framegen = NUE_FRAMEGEN_OFF;
    info->available = NUE_FALSE;
    std::snprintf(info->version, sizeof(info->version), "2 (2-pass fragment)");
#if defined(NUE_HAS_GFX)
    const DeviceFacts f = device_facts(gfx);
    if (!f.live) {
        std::snprintf(info->reason, sizeof(info->reason), "needs a live GPU renderer");
        return;
    }
    if (reason_wrong_renderer(f, kSgsr2Renderers, "D3D11/12, Vulkan, Metal, OpenGL or GLES", info)) return;
    info->available = NUE_TRUE;
    std::snprintf(info->reason, sizeof(info->reason), "needs depth, motion vectors, jitter; objects without motion ghost");
#else
    (void)gfx;
    std::snprintf(info->reason, sizeof(info->reason), "libnue built without the graphics module (NUE_WITH_GFX=OFF)");
#endif
}

#if defined(NUE_HAS_GFX)

constexpr bgfx::ViewId kViewConvert = 240, kViewUpscale = 241, kViewCopy = 242;

struct Blobs {
    const uint8_t *dxbc, *dxil, *spv, *glsl, *essl, *mtl;
    uint32_t dxbc_n, dxil_n, spv_n, glsl_n, essl_n, mtl_n;
};
#define NUE_SGSR2_BLOBS(n) {n##_dxbc, n##_dxil, n##_spv, n##_glsl, n##_essl, n##_mtl, sizeof(n##_dxbc), sizeof(n##_dxil), sizeof(n##_spv), sizeof(n##_glsl), sizeof(n##_essl), sizeof(n##_mtl)}
const Blobs kVs = NUE_SGSR2_BLOBS(vs_upscale);
const Blobs kConvert = NUE_SGSR2_BLOBS(fs_sgsr2_convert);
const Blobs kUpscale = NUE_SGSR2_BLOBS(fs_sgsr2_upscale);
const Blobs kCopy = NUE_SGSR2_BLOBS(fs_bilinear);
#undef NUE_SGSR2_BLOBS

bgfx::ShaderHandle make_shader(const Blobs& b) {
    const uint8_t* p = nullptr;
    uint32_t n = 0;
    switch (bgfx::getRendererType()) {
        case bgfx::RendererType::Direct3D11: p = b.dxbc; n = b.dxbc_n; break;
        case bgfx::RendererType::Direct3D12: p = b.dxil; n = b.dxil_n; break;
        case bgfx::RendererType::Vulkan: p = b.spv; n = b.spv_n; break;
        case bgfx::RendererType::OpenGL: p = b.glsl; n = b.glsl_n; break;
        case bgfx::RendererType::OpenGLES: p = b.essl; n = b.essl_n; break;
        case bgfx::RendererType::Metal: p = b.mtl; n = b.mtl_n; break;
        default: return BGFX_INVALID_HANDLE;
    }
    return bgfx::createShader(bgfx::makeRef(p, n));
}

bgfx::ProgramHandle make_program(const Blobs& fs) {
    bgfx::ShaderHandle v = make_shader(kVs), f = make_shader(fs);
    if (!bgfx::isValid(v) || !bgfx::isValid(f)) {
        if (bgfx::isValid(v)) bgfx::destroy(v);
        if (bgfx::isValid(f)) bgfx::destroy(f);
        return BGFX_INVALID_HANDLE;
    }
    return bgfx::createProgram(v, f, true);
}

struct Gpu {
    bgfx::ProgramHandle convert = BGFX_INVALID_HANDLE, upscale = BGFX_INVALID_HANDLE, copy = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle u_sgsr2 = BGFX_INVALID_HANDLE, u_params = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle s_depth = BGFX_INVALID_HANDLE, s_motion = BGFX_INVALID_HANDLE, s_prev = BGFX_INVALID_HANDLE, s_mdc = BGFX_INVALID_HANDLE,
                        s_input = BGFX_INVALID_HANDLE, s_color = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle mdc = BGFX_INVALID_HANDLE;          // render size, RGBA16F: motion, depth clip
    bgfx::FrameBufferHandle history[2] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};   // output size, RGBA16F
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;
};

void destroy_targets(Gpu& g) {
    if (bgfx::isValid(g.mdc)) bgfx::destroy(g.mdc);
    for (auto& h : g.history)
        if (bgfx::isValid(h)) bgfx::destroy(h);
    g.mdc = g.history[0] = g.history[1] = BGFX_INVALID_HANDLE;
    g.rw = g.rh = g.ow = g.oh = 0;
}

void destroy_gpu(Gpu& g) {
    destroy_targets(g);
    for (bgfx::ProgramHandle p : {g.convert, g.upscale, g.copy})
        if (bgfx::isValid(p)) bgfx::destroy(p);
    if (bgfx::isValid(g.vb)) bgfx::destroy(g.vb);
    for (bgfx::UniformHandle u : {g.u_sgsr2, g.u_params, g.s_depth, g.s_motion, g.s_prev, g.s_mdc, g.s_input, g.s_color})
        if (bgfx::isValid(u)) bgfx::destroy(u);
    g = Gpu();
}

#endif  // NUE_HAS_GFX

struct Impl {
    nue_gfx gfx = nullptr;
    nue_upscale_desc desc{};
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    bool first = true;
    uint32_t parity = 0;            // which history is written this frame
    uint32_t frames_since_reset = 0;
#if defined(NUE_HAS_GFX)
    Gpu gpu;
    uint32_t generation = 0;
    bool has_gpu = false;
#endif
};

#if defined(NUE_HAS_GFX)

struct Grave {
    nue_gfx gfx;
    uint32_t generation;
    Gpu gpu;
};
std::mutex g_mutex;
std::vector<Grave> g_graveyard;
std::vector<Impl*> g_impls;
std::set<nue_gfx> g_watched;
std::map<nue_gfx, std::thread::id> g_render_thread;

bool live_gpu(nue_gfx gfx, nue_gfx_native* n) {
    std::memset(n, 0, sizeof(*n));
    n->struct_size = sizeof(*n);
    if (!gfx || NUE_FAILED(nue_gfx_get_native(gfx, n))) return false;
    return n->bgfx_initialized && renderer_in(n->renderer, kSgsr2Renderers);
}

void flush_graveyard(nue_gfx gfx, uint32_t generation) {
    std::vector<Grave> mine;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        for (size_t i = 0; i < g_graveyard.size();) {
            if (g_graveyard[i].gfx == gfx) {
                mine.push_back(g_graveyard[i]);
                g_graveyard.erase(g_graveyard.begin() + long(i));
            } else {
                ++i;
            }
        }
    }
    for (Grave& g : mine)
        if (g.generation == generation) destroy_gpu(g.gpu);
}

// As spatial.cpp / fsr2.cpp: bgfx is only called on the thread that dispatched for this context; elsewhere the handles are dropped (bgfx frees them at shutdown).
void NUE_CALL on_gfx_event(void*, nue_gfx gfx, nue_gfx_notification what, int32_t, int32_t) {
    if (what != NUE_GFX_NOTIFY_DESTROYING) return;
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    bool alive = NUE_SUCCEEDED(nue_gfx_get_native(gfx, &n)) && n.bgfx_initialized;
    std::vector<Gpu> doomed;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        const auto rt = g_render_thread.find(gfx);
        alive = alive && rt != g_render_thread.end() && rt->second == std::this_thread::get_id();
        if (rt != g_render_thread.end()) g_render_thread.erase(rt);
        for (Impl* im : g_impls)
            if (im->gfx == gfx && im->has_gpu) {
                if (alive && im->generation == n.generation) doomed.push_back(im->gpu);
                im->gpu = Gpu();
                im->has_gpu = false;
            }
        for (size_t i = 0; i < g_graveyard.size();) {
            if (g_graveyard[i].gfx == gfx) {
                if (alive && g_graveyard[i].generation == n.generation) doomed.push_back(g_graveyard[i].gpu);
                g_graveyard.erase(g_graveyard.begin() + long(i));
            } else {
                ++i;
            }
        }
        g_watched.erase(gfx);
    }
    for (Gpu& g : doomed) destroy_gpu(g);
}

struct Vertex {
    float x, y, z, u, v;
};

bool create_gpu(Gpu& g) {
    g.convert = make_program(kConvert);
    g.upscale = make_program(kUpscale);
    g.copy = make_program(kCopy);
    if (!bgfx::isValid(g.convert) || !bgfx::isValid(g.upscale) || !bgfx::isValid(g.copy)) return false;
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    const bool bottom_left = bgfx::getCaps()->originBottomLeft;
    auto tv = [&](float clip_y) { return bottom_left ? clip_y * 0.5f + 0.5f : 0.5f - clip_y * 0.5f; };
    const Vertex tri[3] = {{-1.0f, -1.0f, 0.0f, 0.0f, tv(-1.0f)}, {3.0f, -1.0f, 0.0f, 2.0f, tv(-1.0f)}, {-1.0f, 3.0f, 0.0f, 0.0f, tv(3.0f)}};
    g.vb = bgfx::createVertexBuffer(bgfx::copy(tri, sizeof(tri)), layout);
    g.u_sgsr2 = bgfx::createUniform("u_sgsr2", bgfx::UniformType::Vec4, 5);
    g.u_params = bgfx::createUniform("u_params", bgfx::UniformType::Vec4, 3);
    g.s_depth = bgfx::createUniform("s_depth", bgfx::UniformType::Sampler);
    g.s_motion = bgfx::createUniform("s_motion", bgfx::UniformType::Sampler);
    g.s_prev = bgfx::createUniform("s_prev_output", bgfx::UniformType::Sampler);
    g.s_mdc = bgfx::createUniform("s_mdc", bgfx::UniformType::Sampler);
    g.s_input = bgfx::createUniform("s_input_color", bgfx::UniformType::Sampler);
    g.s_color = bgfx::createUniform("s_color", bgfx::UniformType::Sampler);
    return bgfx::isValid(g.vb);
}

const uint64_t kTargetFlags = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
const uint32_t kLinearClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
const uint32_t kPointClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;

bool create_targets(Gpu& g, int32_t rw, int32_t rh, int32_t ow, int32_t oh) {
    g.mdc = bgfx::createFrameBuffer(uint16_t(rw), uint16_t(rh), bgfx::TextureFormat::RGBA16F, kTargetFlags);
    for (auto& h : g.history) h = bgfx::createFrameBuffer(uint16_t(ow), uint16_t(oh), bgfx::TextureFormat::RGBA16F, kTargetFlags);
    g.rw = rw;
    g.rh = rh;
    g.ow = ow;
    g.oh = oh;
    return bgfx::isValid(g.mdc) && bgfx::isValid(g.history[0]) && bgfx::isValid(g.history[1]);
}

void draw(Gpu& g, bgfx::ViewId view, const char* name, bgfx::FrameBufferHandle fb, uint16_t x, uint16_t y, int32_t w, int32_t h, bgfx::ProgramHandle prog) {
    bgfx::setViewName(view, name);
    bgfx::setViewRect(view, x, y, uint16_t(w), uint16_t(h));
    bgfx::setViewFrameBuffer(view, fb);
    bgfx::setViewClear(view, BGFX_CLEAR_NONE);
    bgfx::setViewTransform(view, nullptr, nullptr);
    bgfx::setVertexBuffer(0, g.vb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(view, prog);
}

#endif  // NUE_HAS_GFX

nue_result check_desc(const nue_upscale_desc* desc) {
    if (desc->flags & NUE_UPSCALE_HDR) return nuei::fail(NUE_ERR_UNSUPPORTED, "SGSR 2 works on SDR colour only (its history clamp assumes 0..1)");
    if (desc->flags & NUE_UPSCALE_LOW_RES_MOTION)   // upscale.h: this flag says the motion vectors are at the OUTPUT size
        return nuei::fail(NUE_ERR_UNSUPPORTED, "SGSR 2: motion vectors at the output size are not supported (render size only)");
    return NUE_OK;
}

nue_result sgsr2_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) {
    const nue_result r = check_desc(desc);
    if (NUE_FAILED(r)) return r;
    auto* im = new Impl();
    im->gfx = gfx;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
#if defined(NUE_HAS_GFX)
    bool watch = false;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_impls.push_back(im);
        watch = g_watched.insert(gfx).second;
    }
    if (watch) nue_gfx_add_listener(gfx, on_gfx_event, nullptr);
#endif
    *out = im;
    return NUE_OK;
}

void sgsr2_destroy(void* impl) {
    auto* im = static_cast<Impl*>(impl);
    if (!im) return;
#if defined(NUE_HAS_GFX)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_impls.erase(std::remove(g_impls.begin(), g_impls.end(), im), g_impls.end());
        if (im->has_gpu) g_graveyard.push_back({im->gfx, im->generation, im->gpu});
    }
#endif
    delete im;
}

nue_result sgsr2_configure(void* impl, const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    auto* im = static_cast<Impl*>(impl);
    const nue_result r = check_desc(desc);
    if (NUE_FAILED(r)) return r;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    im->first = true;
    return NUE_OK;
}

nue_result sgsr2_dispatch(void* impl, const nue_upscale_inputs* in) {
    auto* im = static_cast<Impl*>(impl);
#if defined(NUE_HAS_GFX)
    nue_gfx_native n;
    if (!live_gpu(im->gfx, &n)) return NUE_OK_NOOP;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_render_thread[im->gfx] = std::this_thread::get_id();
    }
    flush_graveyard(im->gfx, n.generation);
    if (im->has_gpu && im->generation != n.generation) {
        im->gpu = Gpu();
        im->has_gpu = false;
    }
    Gpu& g = im->gpu;
    if (!im->has_gpu) {
        if (!create_gpu(g)) {
            destroy_gpu(g);
            return nuei::fail(NUE_ERR_UNSUPPORTED, "SGSR 2: no shaders for this renderer");
        }
        im->generation = n.generation;
        im->has_gpu = true;
        im->first = true;
    }
    const int32_t rw = im->render_w, rh = im->render_h, ow = im->desc.output_width, oh = im->desc.output_height;
    if (g.rw != rw || g.rh != rh || g.ow != ow || g.oh != oh) {
        destroy_targets(g);
        if (!create_targets(g, rw, rh, ow, oh)) {
            destroy_targets(g);
            return nuei::fail(NUE_ERR_OUT_OF_MEMORY, "SGSR 2: cannot create its RGBA16F targets (%dx%d, %dx%d)", rw, rh, ow, oh);
        }
        im->first = true;
    }
    if (in->output_x + ow > 65535 || in->output_y + oh > 65535) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: destination rectangle out of range");

    const bool reset = im->first || (in->flags & NUE_UPSCALE_RESET_HISTORY) != 0;
    im->first = false;
    im->frames_since_reset = reset ? 0u : im->frames_since_reset + 1u;
    const int cur = int(im->parity & 1u), prev = 1 - cur;

    // sgsr2_context_frag.cpp UpdateUniforms
    const float fov_y = in->fov_y_radians > 0.0f ? in->fov_y_radians : 1.0f;
    const float fov_hor = std::tan(fov_y * 0.5f) * float(rw) / float(rh);
    const float scale_y = std::min(20.0f, std::pow(float(ow) * float(oh) / (float(rw) * float(rh)), 3.0f));
    // Qualcomm: 0.3 once the camera has been still for more than 5 frames, else 0. NUE has no camera matrices; the shader already drops it to 0 wherever the
    // pixel moves, so it is 0.3 from the 6th frame after a reset.
    const float min_lerp = im->frames_since_reset > 5u ? 0.3f : 0.0f;
    const float u[20] = {float(rw),
                         float(rh),
                         1.0f / float(rw),
                         1.0f / float(rh),
                         float(ow),
                         float(oh),
                         1.0f / float(ow),
                         1.0f / float(oh),
                         in->jitter_x,
                         in->jitter_y,
                         float(ow) / float(rw),
                         scale_y,
                         fov_hor,
                         min_lerp,
                         reset ? 1.0f : 0.0f,
                         (im->desc.flags & NUE_UPSCALE_INVERTED_DEPTH) ? 1.0f : 0.0f,
                         2.0f / float(rw),
                         2.0f / float(rh),
                         0.0f,
                         0.0f};

    const bgfx::TextureHandle color = {uint16_t(in->color)}, depth = {uint16_t(in->depth)}, motion = {uint16_t(in->motion)};
    // ---- convert: motion (clip space) and depth clip at the render size
    bgfx::setUniform(g.u_sgsr2, u, 5);
    bgfx::setTexture(0, g.s_depth, depth, kPointClamp);
    bgfx::setTexture(1, g.s_motion, motion, kPointClamp);
    draw(g, kViewConvert, "nue sgsr2 convert", g.mdc, 0, 0, rw, rh, g.convert);
    // ---- upscale into this frame's history
    bgfx::setUniform(g.u_sgsr2, u, 5);
    bgfx::setTexture(0, g.s_prev, bgfx::getTexture(g.history[prev]), kLinearClamp);
    bgfx::setTexture(1, g.s_mdc, bgfx::getTexture(g.mdc), kLinearClamp);
    bgfx::setTexture(2, g.s_input, color, kPointClamp);
    draw(g, kViewUpscale, "nue sgsr2 upscale", g.history[cur], 0, 0, ow, oh, g.upscale);
    im->parity ^= 1u;

    // ---- copy into the caller's target at output_x / output_y (1:1, point sampled)
    bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
    if (in->output != NUE_UPSCALE_OUTPUT_BACKBUFFER) {
        const bgfx::TextureHandle ot = {uint16_t(in->output)};
        target = bgfx::createFrameBuffer(1, &ot, false);
        if (!bgfx::isValid(target)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output texture %u is not a render target", in->output);
    }
    const float params[12] = {float(ow), float(oh), 1.0f / float(ow), 1.0f / float(oh), float(ow), float(oh), 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bgfx::setUniform(g.u_params, params, 3);
    bgfx::setTexture(0, g.s_color, bgfx::getTexture(g.history[cur]), kPointClamp);
    draw(g, kViewCopy, "nue sgsr2 copy", target, uint16_t(in->output_x), uint16_t(in->output_y), ow, oh, g.copy);
    if (bgfx::isValid(target)) bgfx::destroy(target);
    ++im->frames;
    return NUE_OK;
#else
    (void)im;
    (void)in;
    return NUE_ERR_UNSUPPORTED;
#endif
}

nue_result sgsr2_stats(void* impl, nue_upscale_stats* out) {
    out->frames_rendered = static_cast<Impl*>(impl)->frames;
    return NUE_OK;
}

}  // namespace

extern const nue_upscaler_ops kSgsr2;
const nue_upscaler_ops kSgsr2 = {sizeof(nue_upscaler_ops), NUE_UPSCALER_SGSR2, "Snapdragon GSR 2", sgsr2_probe, sgsr2_create, sgsr2_destroy, sgsr2_configure,
                                 sgsr2_dispatch, sgsr2_stats, nullptr};

}  // namespace nueup
