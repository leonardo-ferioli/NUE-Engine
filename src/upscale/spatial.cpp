// Built-in spatial upscalers (include/nue/upscale.h): BILINEAR, BICUBIC, LANCZOS, CAS, FSR1 (EASU + RCAS), NIS and SGSR1 (Qualcomm). Each one is one or two bgfx views that draw
// a screen-covering triangle with a fragment shader (src/upscale/shaders/*.sc, precompiled into shaders/generated/*.bin.h by tools/upscale/compile_shaders.ps1).
// They need only the colour image. The math of every shader is src/upscale/reference.h (the CPU reference the tests use).
//
// Threads: probe/create/configure/destroy are [any] and touch no bgfx object; every bgfx call happens in dispatch, which the contract puts on the render
// thread. GPU objects that destroy() meets are parked in a graveyard that the next dispatch (render thread) or NUE_GFX_NOTIFY_DESTROYING empties.
// Device reset: the objects belong to one nue_gfx_native.generation; a dispatch that sees a new generation forgets them (they died with the device) and
// creates them again.
// Views: kViewFirst and kViewFirst + 1 (FSR 1 uses both), see docs/UPSCALING.md "bgfx views". One dispatch per frame and gfx: two dispatches in the same frame
// would share the views.
// Build without the graphics module (NUE_WITH_GFX=OFF): the providers are registered and report "built without the graphics module".
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "nis_coefficients.h"
#include "reference.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <map>
#include <set>
#include <thread>
#include <vector>

#if defined(NUE_HAS_GFX)
#include <bgfx/bgfx.h>

#include "shaders/generated/vs_upscale.bin.h"
#include "shaders/generated/fs_bilinear.bin.h"
#include "shaders/generated/fs_bicubic.bin.h"
#include "shaders/generated/fs_lanczos.bin.h"
#include "shaders/generated/fs_cas.bin.h"
#include "shaders/generated/fs_easu.bin.h"
#include "shaders/generated/fs_rcas.bin.h"
#include "shaders/generated/fs_nis.bin.h"
#include "shaders/generated/fs_sgsr1.bin.h"
#endif

namespace nueup {
namespace {

bool has_hdr(nue_upscaler id) { return id == NUE_UPSCALER_BILINEAR || id == NUE_UPSCALER_BICUBIC || id == NUE_UPSCALER_LANCZOS; }
bool has_sharpen(nue_upscaler id) { return id == NUE_UPSCALER_CAS || id == NUE_UPSCALER_FSR1 || id == NUE_UPSCALER_NIS || id == NUE_UPSCALER_SGSR1; }

uint32_t renderer_mask() {
    return (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN) | (1u << NUE_RENDERER_METAL) | (1u << NUE_RENDERER_OPENGL) |
           (1u << NUE_RENDERER_GLES);
}

#if defined(NUE_HAS_GFX)

constexpr bgfx::ViewId kViewFirst = 248;

enum Fs { FS_BILINEAR, FS_BICUBIC, FS_LANCZOS, FS_CAS, FS_EASU, FS_RCAS, FS_NIS, FS_SGSR1, FS_COUNT };

struct ShaderBlobs {
    const uint8_t *dxbc, *dxil, *spv, *glsl, *essl, *mtl;
    uint32_t dxbc_n, dxil_n, spv_n, glsl_n, essl_n, mtl_n;
};
#define NUE_UPSCALE_BLOBS(n) {n##_dxbc, n##_dxil, n##_spv, n##_glsl, n##_essl, n##_mtl, sizeof(n##_dxbc), sizeof(n##_dxil), sizeof(n##_spv), sizeof(n##_glsl), sizeof(n##_essl), sizeof(n##_mtl)}
const ShaderBlobs kVs = NUE_UPSCALE_BLOBS(vs_upscale);
const ShaderBlobs kFs[FS_COUNT] = {NUE_UPSCALE_BLOBS(fs_bilinear), NUE_UPSCALE_BLOBS(fs_bicubic), NUE_UPSCALE_BLOBS(fs_lanczos), NUE_UPSCALE_BLOBS(fs_cas),
                                   NUE_UPSCALE_BLOBS(fs_easu),     NUE_UPSCALE_BLOBS(fs_rcas),    NUE_UPSCALE_BLOBS(fs_nis),
                                   NUE_UPSCALE_BLOBS(fs_sgsr1)};
#undef NUE_UPSCALE_BLOBS

// The compiled shader of the running renderer, or an invalid handle when this module has no profile for it.
bgfx::ShaderHandle make_shader(const ShaderBlobs& b, const char* name) {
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
    bgfx::ShaderHandle h = bgfx::createShader(bgfx::makeRef(p, n));
    if (bgfx::isValid(h)) bgfx::setName(h, name);
    return h;
}

struct Vertex {
    float x, y, z, u, v;
};

// GPU objects of one provider instance, valid for one gfx generation.
struct Gpu {
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle s_color = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle s_coef = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle params = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle nis = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle coef = BGFX_INVALID_HANDLE;      // NIS coefficient table
    bgfx::ProgramHandle program[FS_COUNT];
    bgfx::FrameBufferHandle mid = BGFX_INVALID_HANDLE;   // FSR 1: EASU result, output size
    int32_t mid_w = 0, mid_h = 0;
    Gpu() {
        for (auto& p : program) p = BGFX_INVALID_HANDLE;
    }
};

void destroy_gpu(Gpu& g) {
    if (bgfx::isValid(g.mid)) bgfx::destroy(g.mid);
    for (auto& p : g.program)
        if (bgfx::isValid(p)) bgfx::destroy(p);
    if (bgfx::isValid(g.coef)) bgfx::destroy(g.coef);
    if (bgfx::isValid(g.nis)) bgfx::destroy(g.nis);
    if (bgfx::isValid(g.params)) bgfx::destroy(g.params);
    if (bgfx::isValid(g.s_coef)) bgfx::destroy(g.s_coef);
    if (bgfx::isValid(g.s_color)) bgfx::destroy(g.s_color);
    if (bgfx::isValid(g.vb)) bgfx::destroy(g.vb);
    g = Gpu();
}

#endif  // NUE_HAS_GFX

struct Impl {
    nue_gfx gfx = nullptr;
    nue_upscaler kind = NUE_UPSCALER_NONE;
    nue_upscale_desc desc{};
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    float gpu_ms = 0.0f;       // GPU time of this upscaler's views in the last frame bgfx reported (nue_upscale_stats.gpu_ms; needs BGFX_DEBUG_PROFILER)
#if defined(NUE_HAS_GFX)
    Gpu gpu;
    uint32_t generation = 0;   // gfx generation the handles of `gpu` belong to
    bool has_gpu = false;
#endif
};

#if defined(NUE_HAS_GFX)

bool live_gpu(nue_gfx gfx, nue_gfx_native* n) {
    if (!gfx) return false;
    std::memset(n, 0, sizeof(*n));
    n->struct_size = sizeof(*n);
    if (NUE_FAILED(nue_gfx_get_native(gfx, n))) return false;
    return n->bgfx_initialized && n->renderer != NUE_RENDERER_NOOP && (renderer_mask() & (1u << n->renderer)) != 0;
}

struct Grave {
    nue_gfx gfx;
    uint32_t generation;
    Gpu gpu;
};
std::mutex g_mutex;
std::vector<Grave> g_graveyard;
std::vector<Impl*> g_impls;    // live instances, guarded by g_mutex
std::set<nue_gfx> g_watched;   // contexts this module listens to, guarded by g_mutex
std::map<nue_gfx, std::thread::id> g_render_thread;   // the thread that last dispatched for a context (its render thread), guarded by g_mutex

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
        if (g.generation == generation) destroy_gpu(g.gpu);   // an older generation died with its device
}

uint16_t half_from_float(float f) {
    uint32_t x;
    std::memcpy(&x, &f, 4);
    const uint32_t sign = (x >> 16) & 0x8000u;
    int32_t exp = int32_t((x >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = x & 0x7FFFFFu;
    if (exp <= 0) return uint16_t(sign);   // the NIS coefficients have no denormal-range values besides 0
    if (exp >= 31) return uint16_t(sign | 0x7C00u);
    mant += 0x1000u;   // round to nearest
    if (mant & 0x800000u) { mant = 0; ++exp; }
    return uint16_t(sign | (uint32_t(exp) << 10) | (mant >> 13));
}

bgfx::TextureHandle create_coef_texture() {
    // 4 x 64 texels: coef_scale[0..3], coef_scale[4..5] 0 0, coef_usm[0..3], coef_usm[4..5] 0 0
    float data[kNisPhaseCount][16];
    for (int p = 0; p < kNisPhaseCount; ++p) {
        for (int i = 0; i < 16; ++i) data[p][i] = 0.0f;
        for (int i = 0; i < 6; ++i) {
            data[p][i < 4 ? i : 4 + (i - 4)] = kNisCoefScale[p][i];
            data[p][i < 4 ? 8 + i : 12 + (i - 4)] = kNisCoefUsm[p][i];
        }
    }
    const uint64_t flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;
    const uint16_t f32caps = bgfx::getCaps()->formats[bgfx::TextureFormat::RGBA32F];
    if (f32caps & BGFX_CAPS_FORMAT_TEXTURE_2D)
        return bgfx::createTexture2D(4, kNisPhaseCount, false, 1, bgfx::TextureFormat::RGBA32F, flags, bgfx::copy(data, sizeof(data)));
    uint16_t half[kNisPhaseCount][16];
    for (int p = 0; p < kNisPhaseCount; ++p)
        for (int i = 0; i < 16; ++i) half[p][i] = half_from_float(data[p][i]);
    return bgfx::createTexture2D(4, kNisPhaseCount, false, 1, bgfx::TextureFormat::RGBA16F, flags, bgfx::copy(half, sizeof(half)));
}

bool uses(nue_upscaler kind, Fs fs) {
    switch (kind) {
        case NUE_UPSCALER_BILINEAR: return fs == FS_BILINEAR;
        case NUE_UPSCALER_BICUBIC: return fs == FS_BICUBIC;
        case NUE_UPSCALER_LANCZOS: return fs == FS_LANCZOS;
        case NUE_UPSCALER_CAS: return fs == FS_CAS;
        case NUE_UPSCALER_FSR1: return fs == FS_EASU || fs == FS_RCAS;
        case NUE_UPSCALER_NIS: return fs == FS_NIS;
        case NUE_UPSCALER_SGSR1: return fs == FS_SGSR1;
        default: return false;
    }
}

const char* const kFsNames[FS_COUNT] = {"nue_upscale_bilinear", "nue_upscale_bicubic", "nue_upscale_lanczos", "nue_upscale_cas",
                                        "nue_upscale_easu",     "nue_upscale_rcas",    "nue_upscale_nis"};

bool create_gpu(Impl& im) {
    Gpu& g = im.gpu;
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    // One triangle covering the target; v follows the renderer's origin so that row 0 of a render-target texture is row 0 of the output on every API.
    const bool bottom_left = bgfx::getCaps()->originBottomLeft;
    auto tv = [&](float clip_y) { return bottom_left ? clip_y * 0.5f + 0.5f : 0.5f - clip_y * 0.5f; };
    const Vertex tri[3] = {{-1.0f, -1.0f, 0.0f, 0.0f, tv(-1.0f)}, {3.0f, -1.0f, 0.0f, 2.0f, tv(-1.0f)}, {-1.0f, 3.0f, 0.0f, 0.0f, tv(3.0f)}};
    g.vb = bgfx::createVertexBuffer(bgfx::copy(tri, sizeof(tri)), layout);
    g.s_color = bgfx::createUniform("s_color", bgfx::UniformType::Sampler);
    g.params = bgfx::createUniform("u_params", bgfx::UniformType::Vec4, 3);
    bgfx::ShaderHandle vs = make_shader(kVs, "nue_upscale_vs");
    bool ok = bgfx::isValid(g.vb) && bgfx::isValid(g.s_color) && bgfx::isValid(g.params) && bgfx::isValid(vs);
    if (ok && im.kind == NUE_UPSCALER_NIS) {
        g.s_coef = bgfx::createUniform("s_coef", bgfx::UniformType::Sampler);
        g.nis = bgfx::createUniform("u_nis", bgfx::UniformType::Vec4, 3);
        g.coef = create_coef_texture();
        ok = bgfx::isValid(g.s_coef) && bgfx::isValid(g.nis) && bgfx::isValid(g.coef);
    }
    for (int i = 0; ok && i < FS_COUNT; ++i) {
        if (!uses(im.kind, Fs(i))) continue;
        bgfx::ShaderHandle fs = make_shader(kFs[i], kFsNames[i]);
        if (!bgfx::isValid(fs)) { ok = false; break; }
        g.program[i] = bgfx::createProgram(vs, fs, false);
        bgfx::destroy(fs);   // bgfx counts the references of a shader: the program keeps it alive
        ok = bgfx::isValid(g.program[i]);
    }
    if (bgfx::isValid(vs)) bgfx::destroy(vs);
    if (!ok) {
        destroy_gpu(g);
        return false;
    }
    return true;
}

struct Pass {
    bgfx::ViewId view;
    Fs fs;
    bgfx::TextureHandle src;
    int32_t src_w, src_h;
    bgfx::FrameBufferHandle target;   // invalid = back buffer
    int32_t dst_w, dst_h;
    uint32_t sampler_flags;
    float sharp, max_value;
    bool clear = false;   // the view covers its whole target: clear it instead of loading it (tile GPUs read nothing from memory; every pixel is overwritten)
};

const uint32_t kLinear = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIP_POINT;
const uint32_t kPoint = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;

// (ox, oy): top-left corner of the destination rectangle inside the target (nue_upscale_inputs.output_x / output_y); the triangle covers the view rectangle, and the
// shaders work in coordinates relative to it, so only the view rectangle moves.
void run_pass(const Gpu& g, const Pass& p, const float* nis_params, int32_t ox = 0, int32_t oy = 0) {
    bgfx::setViewName(p.view, "nue upscale");
    bgfx::setViewRect(p.view, uint16_t(ox), uint16_t(oy), uint16_t(p.dst_w), uint16_t(p.dst_h));
    bgfx::setViewFrameBuffer(p.view, p.target);
    bgfx::setViewClear(p.view, p.clear ? BGFX_CLEAR_COLOR : BGFX_CLEAR_NONE, 0x00000000);
    bgfx::setViewTransform(p.view, nullptr, nullptr);
    const float params[12] = {float(p.src_w), float(p.src_h), 1.0f / float(p.src_w), 1.0f / float(p.src_h),
                              float(p.dst_w), float(p.dst_h), float(p.src_w) / float(p.dst_w), float(p.src_h) / float(p.dst_h),
                              p.sharp,        p.max_value,    0.0f,                  0.0f};
    bgfx::setUniform(g.params, params, 3);
    bgfx::setTexture(0, g.s_color, p.src, p.sampler_flags);
    if (nis_params) {
        bgfx::setUniform(g.nis, nis_params, 3);
        bgfx::setTexture(1, g.s_coef, g.coef);
    }
    bgfx::setVertexBuffer(0, g.vb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(p.view, g.program[p.fs]);
}

// The context is being destroyed with bgfx still alive. nue_gfx_destroy notifies on the render thread; when the window is destroyed first the notification
// comes from whatever thread destroys the window (docs from the gfx session). bgfx may only be called on the render thread, so the objects are destroyed
// here only when this is the thread that dispatched for this context; otherwise they are dropped: bgfx releases them when it shuts down (MANAGED mode).
// In PREPARE mode with a client that keeps bgfx alive after the context, those few handles stay until bgfx::shutdown.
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

#endif  // NUE_HAS_GFX

// ---- provider entry points

void sp_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = NUE_UPSCALE_CAP_SPATIAL | (has_hdr(info->id) ? NUE_UPSCALE_CAP_HDR : 0u) | (has_sharpen(info->id) ? NUE_UPSCALE_CAP_SHARPEN : 0u);
    info->renderers = renderer_mask();
    info->max_framegen = NUE_FRAMEGEN_OFF;
    if (info->id == NUE_UPSCALER_FSR1) std::snprintf(info->version, sizeof(info->version), "1.0 (EASU+RCAS)");
    if (info->id == NUE_UPSCALER_CAS) std::snprintf(info->version, sizeof(info->version), "1.0");
    if (info->id == NUE_UPSCALER_NIS) std::snprintf(info->version, sizeof(info->version), "1.0.3");
    if (info->id == NUE_UPSCALER_SGSR1) std::snprintf(info->version, sizeof(info->version), "1 (mobile, RGBA)");
#if defined(NUE_HAS_GFX)
    nue_gfx_native n;
    if (!gfx) {
        info->available = NUE_FALSE;
        std::snprintf(info->reason, sizeof(info->reason), "no graphics context");
        return;
    }
    if (!live_gpu(gfx, &n)) {
        info->available = NUE_FALSE;
        std::snprintf(info->reason, sizeof(info->reason), "needs a live GPU renderer (D3D11/12, Vulkan, Metal, OpenGL, GLES), not NOOP");
        return;
    }
    info->available = NUE_TRUE;
    if (info->id == NUE_UPSCALER_CAS) std::snprintf(info->reason, sizeof(info->reason), "sharpens only: render size equals output size");
    if (info->id == NUE_UPSCALER_NIS) std::snprintf(info->reason, sizeof(info->reason), "SDR only; scale limited to 2.0x");
#else
    (void)gfx;
    info->available = NUE_FALSE;
    std::snprintf(info->reason, sizeof(info->reason), "libnue built without the graphics module (NUE_WITH_GFX=OFF)");
#endif
}

nue_result sp_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) {
    if ((desc->flags & NUE_UPSCALE_HDR) && !has_hdr(desc->upscaler))
        return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s' works on SDR colour only (it clamps to 0..1); use BILINEAR, BICUBIC or LANCZOS for HDR",
                          nue_upscaler_name(desc->upscaler));
    auto* im = new Impl();
    im->gfx = gfx;
    im->kind = desc->upscaler;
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

void sp_destroy(void* impl) {
    auto* im = static_cast<Impl*>(impl);
    if (!im) return;
#if defined(NUE_HAS_GFX)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_impls.erase(std::remove(g_impls.begin(), g_impls.end(), im), g_impls.end());
        if (im->has_gpu) g_graveyard.push_back({im->gfx, im->generation, im->gpu});   // emptied by the next dispatch on the render thread
    }
#endif
    delete im;
}

nue_result sp_configure(void* impl, const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    auto* im = static_cast<Impl*>(impl);
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    return NUE_OK;   // the intermediate target follows the output size lazily in dispatch
}

nue_result sp_dispatch(void* impl, const nue_upscale_inputs* in) {
    auto* im = static_cast<Impl*>(impl);
#if defined(NUE_HAS_GFX)
    nue_gfx_native n;
    if (!live_gpu(im->gfx, &n)) return NUE_OK_NOOP;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_render_thread[im->gfx] = std::this_thread::get_id();
    }
    flush_graveyard(im->gfx, n.generation);
    if (im->has_gpu && im->generation != n.generation) {   // the device was rebuilt: the old handles are gone
        im->gpu = Gpu();
        im->has_gpu = false;
    }
    if (!im->has_gpu) {
        if (!create_gpu(*im)) return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s': no shaders for this renderer", nue_upscaler_name(im->kind));
        im->generation = n.generation;
        im->has_gpu = true;
    }
    {   // GPU time of the previous frame's upscale views (bgfx fills per-view times only with BGFX_DEBUG_PROFILER; 0 otherwise)
        const bgfx::Stats* st = bgfx::getStats();
        int64_t ticks = 0;
        for (uint16_t v = 0; st && v < st->numViews; ++v)
            if (st->viewStats[v].view == kViewFirst || st->viewStats[v].view == kViewFirst + 1) ticks += st->viewStats[v].gpuTimeEnd - st->viewStats[v].gpuTimeBegin;
        im->gpu_ms = (st && st->gpuTimerFreq > 0 && ticks > 0) ? float(double(ticks) * 1000.0 / double(st->gpuTimerFreq)) : 0.0f;
    }
    Gpu& g = im->gpu;
    const int32_t ow = im->desc.output_width, oh = im->desc.output_height;
    // the colour's real size (API 0.1.11: a game that picks its own resolution), else the handle's render size
    const int32_t sw = in->color_width > 0 ? in->color_width : im->render_w;
    const int32_t sh = in->color_height > 0 ? in->color_height : im->render_h;
    if (im->kind == NUE_UPSCALER_CAS && (sw != ow || sh != oh))
        return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "CAS only sharpens: the colour (%dx%d) must have the output size (%dx%d)", sw, sh, ow, oh);
    const bgfx::TextureHandle color = {uint16_t(in->color)};
    const float maxv = (im->desc.flags & NUE_UPSCALE_HDR) ? 65504.0f : 1.0f;

    bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
    bool own_target = false;
    if (in->output != NUE_UPSCALE_OUTPUT_BACKBUFFER) {
        const bgfx::TextureHandle ot = {uint16_t(in->output)};
        target = bgfx::createFrameBuffer(1, &ot, false);
        if (!bgfx::isValid(target)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output texture %u is not a render target", in->output);
        own_target = true;
    }

    const float sharp = std::min(std::max(im->desc.sharpness, 0.0f), 1.0f);
    const int32_t ox = in->output_x, oy = in->output_y;   // the core refuses negative values
    if (ox + ow > 65535 || oy + oh > 65535) {
        if (own_target) bgfx::destroy(target);
        return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: destination rectangle out of range");
    }
    // Tile-based GPUs (Mali, Adreno, Apple; renderers Vulkan / Metal / GLES): a view without a clear LOADS its target into tile memory before drawing (a
    // full read of the target from memory). Every pass here overwrites every pixel of its rectangle without blending, so when the rectangle is the whole
    // target the view clears instead (Vulkan: loadOp CLEAR, free on a tiler) and the image is the same. With letterbox bars (a smaller rectangle) the
    // rest of the target must survive: those views still load. Direct3D keeps loading (no tiler; a clear would only add work).
    const bool tiler_api = n.renderer == NUE_RENDERER_VULKAN || n.renderer == NUE_RENDERER_METAL || n.renderer == NUE_RENDERER_GLES;
    bool whole_target = false;
    if (tiler_api && ox == 0 && oy == 0) {
        if (in->output == NUE_UPSCALE_OUTPUT_BACKBUFFER) {
            whole_target = n.pixel_width == ow && n.pixel_height == oh;
        } else {
            nue_gfx_native_texture t;
            std::memset(&t, 0, sizeof(t));
            t.struct_size = sizeof(t);
            whole_target = NUE_SUCCEEDED(nue_gfx_get_native_texture(im->gfx, in->output, &t)) && t.width == ow && t.height == oh;
        }
    }
    switch (im->kind) {
        case NUE_UPSCALER_BILINEAR: run_pass(g, {kViewFirst, FS_BILINEAR, color, sw, sh, target, ow, oh, kLinear, 0.0f, maxv, whole_target}, nullptr, ox, oy); break;
        case NUE_UPSCALER_BICUBIC: run_pass(g, {kViewFirst, FS_BICUBIC, color, sw, sh, target, ow, oh, kLinear, 0.0f, maxv, whole_target}, nullptr, ox, oy); break;
        case NUE_UPSCALER_LANCZOS: run_pass(g, {kViewFirst, FS_LANCZOS, color, sw, sh, target, ow, oh, kPoint, 0.0f, maxv, whole_target}, nullptr, ox, oy); break;
        case NUE_UPSCALER_CAS: run_pass(g, {kViewFirst, FS_CAS, color, sw, sh, target, ow, oh, kPoint, sharp, 1.0f, whole_target}, nullptr, ox, oy); break;
        case NUE_UPSCALER_FSR1: {
            if (!bgfx::isValid(g.mid) || g.mid_w != ow || g.mid_h != oh) {
                if (bgfx::isValid(g.mid)) bgfx::destroy(g.mid);
                const bool f16 = (bgfx::getCaps()->formats[bgfx::TextureFormat::RGBA16F] & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) != 0;
                g.mid = bgfx::createFrameBuffer(uint16_t(ow), uint16_t(oh), f16 ? bgfx::TextureFormat::RGBA16F : bgfx::TextureFormat::RGBA8,
                                                kPoint | BGFX_TEXTURE_RT);
                g.mid_w = ow;
                g.mid_h = oh;
                if (!bgfx::isValid(g.mid)) {
                    if (own_target) bgfx::destroy(target);
                    return nuei::fail(NUE_ERR_OUT_OF_MEMORY, "FSR 1: cannot create the %dx%d intermediate target", ow, oh);
                }
            }
            run_pass(g, {kViewFirst, FS_EASU, color, sw, sh, g.mid, ow, oh, kPoint, 0.0f, 1.0f, tiler_api}, nullptr);   // the intermediate is exactly ow x oh
            run_pass(g, {bgfx::ViewId(kViewFirst + 1), FS_RCAS, bgfx::getTexture(g.mid), ow, oh, target, ow, oh, kPoint, ref::rcas_strength_from_sharpness(sharp), 1.0f,
                      whole_target},
                     nullptr, ox, oy);
            break;
        }
        case NUE_UPSCALER_NIS: {
            const ref::NisConfig c = ref::nis_config(sharp);
            const float nis[12] = {c.detectRatio,   c.detectThres, c.minContrastRatio, c.ratioNorm,          c.contrastBoost, c.eps,
                                   c.sharpStartY,   c.sharpScaleY, c.sharpStrengthMin, c.sharpStrengthScale, c.sharpLimitMin, c.sharpLimitScale};
            run_pass(g, {kViewFirst, FS_NIS, color, sw, sh, target, ow, oh, kLinear, 0.0f, 1.0f, whole_target}, nis, ox, oy);
            break;
        }
        // Qualcomm's EdgeSharpness 1..2 (its default 2 = sharpness 1); bilinear sampler for the centre tap, the gathers read texel centres
        case NUE_UPSCALER_SGSR1: run_pass(g, {kViewFirst, FS_SGSR1, color, sw, sh, target, ow, oh, kLinear, 1.0f + sharp, 1.0f, whole_target}, nullptr, ox, oy); break;
        default: break;
    }
    if (own_target) bgfx::destroy(target);   // bgfx keeps it alive until the frame that uses it was rendered
    ++im->frames;
    return NUE_OK;
#else
    (void)im;
    (void)in;
    return NUE_ERR_UNSUPPORTED;
#endif
}

nue_result sp_stats(void* impl, nue_upscale_stats* out) {
    auto* im = static_cast<Impl*>(impl);
    out->frames_rendered = im->frames;
    out->gpu_ms = im->gpu_ms;
    return NUE_OK;
}

// CAS never scales (the core already keeps its render size at the output size); NIS is defined for 1x..2x only (NVScalerUpdateConfig refuses more).
float nis_quality_scale(nue_upscale_quality q, float custom) { return std::min(nue_upscale_quality_scale(q, custom), 2.0f); }
float cas_quality_scale(nue_upscale_quality, float) { return 1.0f; }

}  // namespace

#define NUE_SPATIAL_OPS(ID, NAME, QS) {sizeof(nue_upscaler_ops), ID, NAME, sp_probe, sp_create, sp_destroy, sp_configure, sp_dispatch, sp_stats, QS}
extern const nue_upscaler_ops kBilinear, kBicubic, kLanczos, kCas, kFsr1, kNis, kSgsr1;
const nue_upscaler_ops kBilinear = NUE_SPATIAL_OPS(NUE_UPSCALER_BILINEAR, "Bilinear", nullptr);
const nue_upscaler_ops kBicubic = NUE_SPATIAL_OPS(NUE_UPSCALER_BICUBIC, "Bicubic", nullptr);
const nue_upscaler_ops kLanczos = NUE_SPATIAL_OPS(NUE_UPSCALER_LANCZOS, "Lanczos", nullptr);
const nue_upscaler_ops kCas = NUE_SPATIAL_OPS(NUE_UPSCALER_CAS, "FidelityFX CAS", cas_quality_scale);
const nue_upscaler_ops kFsr1 = NUE_SPATIAL_OPS(NUE_UPSCALER_FSR1, "FSR 1", nullptr);
const nue_upscaler_ops kNis = NUE_SPATIAL_OPS(NUE_UPSCALER_NIS, "NVIDIA Image Scaling", nis_quality_scale);
const nue_upscaler_ops kSgsr1 = NUE_SPATIAL_OPS(NUE_UPSCALER_SGSR1, "Snapdragon GSR 1", nullptr);
#undef NUE_SPATIAL_OPS

}  // namespace nueup
