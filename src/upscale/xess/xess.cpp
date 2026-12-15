// XESS: Intel XeSS super resolution through the runtime the game ships (libxess.dll next to the executable), loaded at run time; nothing of Intel's runtime
// is in NUE. Intel's public headers (xess/inc/xess.h, xess_d3d12.h: MIT since intel/xess de0fb9c1c510661c571164e1418ceca8101dab69, "Update license to MIT for
// public headers only") are copied unchanged. libxess.dll is under the Intel Simplified Software License (binary redistribution only, unmodified, with the
// copyright notice and terms, no reverse engineering): the game that ships it follows that licence (src/upscale/README.md).
//
// Wired: Direct3D 12 (XeSS runs there on non-Intel GPUs with SM 6.4 and DP4a). Inside a gfx native pass (after view 240) on bgfx's ID3D12GraphicsCommandList:
// the first time, xessD3D12CreateContext + xessForceLegacyScaleFactors (so XeSS's input size for a quality mode is NUE's: 1.3 / 1.5 / 1.7 / 2.0 / 3.0) +
// xessSetVelocityScale(-1, -1) (XeSS takes previous minus current, NUE gives current minus previous) + xessD3D12Init; every frame: barriers to the states
// XeSS requires (inputs NON_PIXEL_SHADER_RESOURCE, output UNORDERED_ACCESS), xessD3D12Execute, barriers back to bgfx's states. The output is this provider's
// RGBA16F texture; view 241 copies it into the caller's target at output_x / output_y. A context is replaced (not re-initialised) when sizes, quality or
// flags change; old contexts are destroyed by a later pass four frames after their last use.
// Not wired: Direct3D 11 (libxess_dx11.dll, Intel GPUs only) and Vulkan (XeSS needs instance / device extensions and device features enabled when bgfx
// creates its device): the probe says so.
// Run on 2026-12-15 on an AMD Radeon Vega iGPU (D3D12, libxess.dll from XeSS SDK 3.0.2, kept in src/upscale/runtimes/xess): that GPU / driver computes
// XeSS wrong, outside NUE too (see xess_probe); XeSS is offered on Intel GPUs only, where it has not run. Unverified: the jitter sign (NUE's convention
// is passed as is), the motion-vector sign (-1 scale).
#include "internal/core_internal.h"
#include "internal/upscale_provider.h"
#include "../probe_util.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#if defined(_WIN32) && defined(NUE_HAS_GFX)
#define NUE_XESS_ENABLED 1
#include <bgfx/bgfx.h>

#include "inc/xess_d3d12.h"
#include "../shaders/generated/vs_upscale.bin.h"
#include "../shaders/generated/fs_bilinear.bin.h"
#else
#define NUE_XESS_ENABLED 0
#endif

namespace nueup {

extern const uint32_t kTemporalCaps;   // vendor_runtime.cpp

namespace {

constexpr uint32_t kXessRenderers = (1u << NUE_RENDERER_D3D11) | (1u << NUE_RENDERER_D3D12) | (1u << NUE_RENDERER_VULKAN);

#if NUE_XESS_ENABLED

// ---- the runtime (process-wide)
struct Runtime {
    std::mutex m;
    bool tried = false;
    HMODULE dll = nullptr;
    char why[96] = "";
    decltype(&xessGetVersion) GetVersion = nullptr;
    decltype(&xessD3D12CreateContext) CreateContext = nullptr;
    decltype(&xessD3D12Init) Init = nullptr;
    decltype(&xessD3D12Execute) Execute = nullptr;
    decltype(&xessDestroyContext) DestroyContext = nullptr;
    decltype(&xessSetVelocityScale) SetVelocityScale = nullptr;
    decltype(&xessForceLegacyScaleFactors) ForceLegacyScaleFactors = nullptr;
};
Runtime& rt() {
    static Runtime* r = new Runtime();   // the DLL stays loaded for the life of the process
    return *r;
}

// Loads libxess.dll from the executable's directory only (a full path: the search path is never used). Caller holds rt().m.
bool load_locked(Runtime& r) {
    if (r.tried) return r.dll != nullptr;
    r.tried = true;
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    wchar_t* slash = (n > 0 && n < MAX_PATH) ? wcsrchr(path, L'\\') : nullptr;
    if (!slash || size_t(slash - path) + 16 >= MAX_PATH) {
        std::snprintf(r.why, sizeof(r.why), "cannot resolve the executable's directory");
        return false;
    }
    wcscpy_s(slash + 1, MAX_PATH - size_t(slash + 1 - path), L"libxess.dll");
    r.dll = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);   // its dependencies (MSVC runtime) are looked up next to it first
    if (!r.dll) {
        std::snprintf(r.why, sizeof(r.why), "libxess.dll not installed next to the game");
        return false;
    }
    auto get = [&](const char* name) { return GetProcAddress(r.dll, name); };
    r.GetVersion = reinterpret_cast<decltype(r.GetVersion)>(get("xessGetVersion"));
    r.CreateContext = reinterpret_cast<decltype(r.CreateContext)>(get("xessD3D12CreateContext"));
    r.Init = reinterpret_cast<decltype(r.Init)>(get("xessD3D12Init"));
    r.Execute = reinterpret_cast<decltype(r.Execute)>(get("xessD3D12Execute"));
    r.DestroyContext = reinterpret_cast<decltype(r.DestroyContext)>(get("xessDestroyContext"));
    r.SetVelocityScale = reinterpret_cast<decltype(r.SetVelocityScale)>(get("xessSetVelocityScale"));
    r.ForceLegacyScaleFactors = reinterpret_cast<decltype(r.ForceLegacyScaleFactors)>(get("xessForceLegacyScaleFactors"));
    if (!r.CreateContext || !r.Init || !r.Execute || !r.DestroyContext || !r.SetVelocityScale) {
        std::snprintf(r.why, sizeof(r.why), "libxess.dll lacks a D3D12 entry point NUE uses");
        FreeLibrary(r.dll);
        r.dll = nullptr;
        return false;
    }
    return true;
}

xess_quality_settings_t quality_of(nue_upscale_quality q, float custom) {
    float s = nue_upscale_quality_scale(q, custom);
    if (q != NUE_UPSCALE_CUSTOM) {
        switch (q) {
            case NUE_UPSCALE_NATIVE_AA: return XESS_QUALITY_SETTING_AA;
            case NUE_UPSCALE_ULTRA_QUALITY: return XESS_QUALITY_SETTING_ULTRA_QUALITY;
            case NUE_UPSCALE_QUALITY: return XESS_QUALITY_SETTING_QUALITY;
            case NUE_UPSCALE_BALANCED: return XESS_QUALITY_SETTING_BALANCED;
            case NUE_UPSCALE_PERFORMANCE: return XESS_QUALITY_SETTING_PERFORMANCE;
            case NUE_UPSCALE_ULTRA_PERFORMANCE: return XESS_QUALITY_SETTING_ULTRA_PERFORMANCE;
            default: break;
        }
    }
    // CUSTOM: the legacy mode whose factor is nearest (XeSS takes input sizes within the mode's range)
    if (s < 1.15f) return XESS_QUALITY_SETTING_AA;
    if (s < 1.4f) return XESS_QUALITY_SETTING_ULTRA_QUALITY;
    if (s < 1.6f) return XESS_QUALITY_SETTING_QUALITY;
    if (s < 1.85f) return XESS_QUALITY_SETTING_BALANCED;
    if (s < 2.5f) return XESS_QUALITY_SETTING_PERFORMANCE;
    return XESS_QUALITY_SETTING_ULTRA_PERFORMANCE;
}

// ---- one XeSS context (per upscaler handle and configuration); shared with the native passes
struct Context {
    xess_context_handle_t h = nullptr;
    bool failed = false;
    char why[96] = "";
    uint32_t last_frame = 0;
    nue_upscale_desc desc{};
};

struct PassData {
    std::shared_ptr<Context> ctx;
    uint32_t color = 0, depth = 0, motion = 0, output = 0;
    int32_t rw = 0, rh = 0, ow = 0, oh = 0;
    float jx = 0.0f, jy = 0.0f, exposure = 1.0f;
    bool reset = false;
};

std::mutex g_mutex;
std::vector<std::shared_ptr<Context>> g_retired;

void barrier(ID3D12GraphicsCommandList* cl, ID3D12Resource* res, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to, std::vector<D3D12_RESOURCE_BARRIER>& out) {
    if (!res || from == to) return;
    D3D12_RESOURCE_BARRIER b = {};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = res;
    b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = from;
    b.Transition.StateAfter = to;
    out.push_back(b);
    (void)cl;
}

void NUE_CALL native_pass(void* userdata, nue_gfx gfx, const nue_gfx_native_pass* pass) {
    std::unique_ptr<PassData> pd(static_cast<PassData*>(userdata));
    Runtime& r = rt();
    {   // contexts of destroyed / reconfigured handles: destroyed four frames after their last execute
        std::lock_guard<std::mutex> lock(g_mutex);
        for (size_t i = 0; i < g_retired.size();) {
            Context& c = *g_retired[i];
            if (!c.h || pass->frame_index - c.last_frame >= 4u) {
                if (c.h) r.DestroyContext(c.h);
                c.h = nullptr;
                g_retired.erase(g_retired.begin() + long(i));
            } else {
                ++i;
            }
        }
    }
    Context& ctx = *pd->ctx;
    if (ctx.failed || pass->renderer != NUE_RENDERER_D3D12) return;
    auto* device = reinterpret_cast<ID3D12Device*>(static_cast<uintptr_t>(pass->device));
    auto* cl = reinterpret_cast<ID3D12GraphicsCommandList*>(static_cast<uintptr_t>(pass->command_list));
    if (!ctx.h) {
        xess_result_t res = r.CreateContext(device, &ctx.h);
        if (res != XESS_RESULT_SUCCESS || !ctx.h) {
            ctx.h = nullptr;
            ctx.failed = true;
            std::snprintf(ctx.why, sizeof(ctx.why), res == XESS_RESULT_ERROR_UNSUPPORTED_DEVICE ? "XeSS does not support this GPU (needs SM 6.4 + DP4a)"
                                                                                               : "xessD3D12CreateContext failed (%d)", int(res));
            return;
        }
        if (r.ForceLegacyScaleFactors) r.ForceLegacyScaleFactors(ctx.h, true);
        r.SetVelocityScale(ctx.h, -1.0f, -1.0f);
        xess_d3d12_init_params_t init = {};
        init.outputResolution.x = uint32_t(pd->ow);
        init.outputResolution.y = uint32_t(pd->oh);
        init.qualitySetting = quality_of(ctx.desc.quality, ctx.desc.custom_scale);
        init.initFlags = XESS_INIT_FLAG_NONE;
        if (!(ctx.desc.flags & NUE_UPSCALE_HDR)) init.initFlags |= XESS_INIT_FLAG_LDR_INPUT_COLOR;
        if (ctx.desc.flags & NUE_UPSCALE_INVERTED_DEPTH) init.initFlags |= XESS_INIT_FLAG_INVERTED_DEPTH;
        if (ctx.desc.flags & NUE_UPSCALE_AUTO_EXPOSURE) init.initFlags |= XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE;
        res = r.Init(ctx.h, &init);
        if (res != XESS_RESULT_SUCCESS) {
            ctx.failed = true;
            std::snprintf(ctx.why, sizeof(ctx.why), "xessD3D12Init failed (%d)", int(res));
            return;
        }
        pd->reset = true;
    }
    nue_gfx_native_texture t[4];
    const uint32_t ids[4] = {pd->color, pd->depth, pd->motion, pd->output};
    for (int i = 0; i < 4; ++i) {
        std::memset(&t[i], 0, sizeof(t[i]));
        t[i].struct_size = sizeof(t[i]);
        if (NUE_FAILED(nue_gfx_get_native_texture(gfx, ids[i], &t[i])) || !t[i].resource) {
            ctx.failed = true;
            std::snprintf(ctx.why, sizeof(ctx.why), "no ID3D12Resource for bgfx texture %u", ids[i]);
            return;
        }
    }
    ID3D12Resource* res[4];
    for (int i = 0; i < 4; ++i) res[i] = reinterpret_cast<ID3D12Resource*>(static_cast<uintptr_t>(t[i].resource));
    const D3D12_RESOURCE_STATES want[4] = {D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
                                           D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_UNORDERED_ACCESS};
    std::vector<D3D12_RESOURCE_BARRIER> to, back;
    for (int i = 0; i < 4; ++i) {
        barrier(cl, res[i], D3D12_RESOURCE_STATES(t[i].state), want[i], to);
        barrier(cl, res[i], want[i], D3D12_RESOURCE_STATES(t[i].state), back);
    }
    if (!to.empty()) cl->ResourceBarrier(UINT(to.size()), to.data());
    xess_d3d12_execute_params_t ex = {};
    ex.pColorTexture = res[0];
    ex.pDepthTexture = res[1];
    ex.pVelocityTexture = res[2];
    ex.pOutputTexture = res[3];
    ex.jitterOffsetX = pd->jx;
    ex.jitterOffsetY = pd->jy;
    ex.exposureScale = pd->exposure;
    ex.resetHistory = pd->reset ? 1u : 0u;
    ex.inputWidth = uint32_t(pd->rw);
    ex.inputHeight = uint32_t(pd->rh);
    const xess_result_t er = r.Execute(ctx.h, cl, &ex);
    if (!back.empty()) cl->ResourceBarrier(UINT(back.size()), back.data());
    if (er != XESS_RESULT_SUCCESS) {
        ctx.failed = true;
        std::snprintf(ctx.why, sizeof(ctx.why), "xessD3D12Execute failed (%d)", int(er));
        return;
    }
    ctx.last_frame = pass->frame_index;
}

// ---- bgfx side
constexpr bgfx::ViewId kViewPass = 240, kViewCopy = 241;
const uint32_t kPointClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_MIN_POINT | BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIP_POINT;

struct Gpu {
    bgfx::ProgramHandle copy = BGFX_INVALID_HANDLE;
    bgfx::VertexBufferHandle vb = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle s_color = BGFX_INVALID_HANDLE, u_params = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle out = BGFX_INVALID_HANDLE;   // output size, RGBA16F, UAV: XeSS writes it
    int32_t ow = 0, oh = 0;
    bgfx::TextureFormat::Enum out_format = bgfx::TextureFormat::Unknown;
    uint32_t generation = 0;
    bool ready = false;
};

// XeSS: "The output must be in the same format and color space as the input" (xess_sr_developer_guide, Output). The output texture takes the colour's
// format when bgfx has it as a UAV format, RGBA16F otherwise.
bgfx::TextureFormat::Enum output_format_for(nue_gfx gfx, uint32_t color) {
    nue_gfx_native_texture t;
    std::memset(&t, 0, sizeof(t));
    t.struct_size = sizeof(t);
    if (NUE_SUCCEEDED(nue_gfx_get_native_texture(gfx, color, &t))) {
        switch (DXGI_FORMAT(t.native_format)) {
            case DXGI_FORMAT_R8G8B8A8_UNORM:
            case DXGI_FORMAT_R8G8B8A8_TYPELESS: return bgfx::TextureFormat::RGBA8;
            case DXGI_FORMAT_B8G8R8A8_UNORM:
            case DXGI_FORMAT_B8G8R8A8_TYPELESS: return bgfx::TextureFormat::BGRA8;
            case DXGI_FORMAT_R10G10B10A2_UNORM:
            case DXGI_FORMAT_R10G10B10A2_TYPELESS: return bgfx::TextureFormat::RGB10A2;
            case DXGI_FORMAT_R11G11B10_FLOAT: return bgfx::TextureFormat::RG11B10F;
            case DXGI_FORMAT_R32G32B32A32_FLOAT:
            case DXGI_FORMAT_R32G32B32A32_TYPELESS: return bgfx::TextureFormat::RGBA32F;
            default: break;
        }
    }
    return bgfx::TextureFormat::RGBA16F;
}

struct Vertex {
    float x, y, z, u, v;
};

bool create_gpu(Gpu& g) {
    g.copy = bgfx::createProgram(bgfx::createShader(bgfx::makeRef(vs_upscale_dxil, sizeof(vs_upscale_dxil))),
                                 bgfx::createShader(bgfx::makeRef(fs_bilinear_dxil, sizeof(fs_bilinear_dxil))), true);
    bgfx::VertexLayout layout;
    layout.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float).end();
    const bool bottom_left = bgfx::getCaps()->originBottomLeft;
    auto tv = [&](float clip_y) { return bottom_left ? clip_y * 0.5f + 0.5f : 0.5f - clip_y * 0.5f; };
    const Vertex tri[3] = {{-1.0f, -1.0f, 0.0f, 0.0f, tv(-1.0f)}, {3.0f, -1.0f, 0.0f, 2.0f, tv(-1.0f)}, {-1.0f, 3.0f, 0.0f, 0.0f, tv(3.0f)}};
    g.vb = bgfx::createVertexBuffer(bgfx::copy(tri, sizeof(tri)), layout);
    g.s_color = bgfx::createUniform("s_color", bgfx::UniformType::Sampler);
    g.u_params = bgfx::createUniform("u_params", bgfx::UniformType::Vec4, 3);
    return bgfx::isValid(g.copy) && bgfx::isValid(g.vb);
}

#endif  // NUE_XESS_ENABLED

struct Impl {
    nue_gfx gfx = nullptr;
    nue_upscale_desc desc{};
    int32_t render_w = 1, render_h = 1;
    uint32_t frames = 0;
    bool reset_next = true;
#if NUE_XESS_ENABLED
    Gpu gpu;
    std::shared_ptr<Context> ctx;
#endif
};

void xess_probe(nue_gfx gfx, nue_upscaler_info* info) {
    info->caps = kTemporalCaps | NUE_UPSCALE_CAP_ML;
    info->caps &= ~NUE_UPSCALE_CAP_REACTIVE_MASK;   // the responsive mask is not wired
    info->renderers = kXessRenderers;
    info->max_framegen = NUE_FRAMEGEN_OFF;           // XeSS frame generation is a separate SDK, not wired
    info->available = NUE_FALSE;
    const DeviceFacts f = device_facts(gfx);
#if NUE_XESS_ENABLED
    if (!f.live) {
        std::snprintf(info->reason, sizeof(info->reason), "needs a live Direct3D 12 renderer and libxess.dll");
        return;
    }
    if (reason_wrong_renderer(f, kXessRenderers, "D3D12 (D3D11, Vulkan: not wired)", info)) return;
    if (f.renderer == NUE_RENDERER_D3D11) {
        std::snprintf(info->reason, sizeof(info->reason), "XeSS on D3D11 is not wired (Intel GPUs only, libxess_dx11.dll): use D3D12");
        return;
    }
    if (f.renderer == NUE_RENDERER_VULKAN) {
        std::snprintf(info->reason, sizeof(info->reason), "XeSS on Vulkan is not wired (needs device features before bgfx): use D3D12");
        return;
    }
    // Measured on 2026-12-15 with libxess.dll 2.0.2.68 (XeSS SDK 3.0.2): on an AMD Radeon Vega 8 (Ryzen 4000 "Renoir", PCI 1002:1636, GCN wave64, driver
    // 27.20.14078.2007) XeSS computes wrong pixels (mostly 0, a regular pattern, growing with scale and history; flat grey 2x: 20% after 1 frame) through NUE
    // AND through a minimal D3D12 program without bgfx or NUE (tools/upscale/xess_d3d12_check.cpp: same 20%), while the same program on WARP (Microsoft's
    // software D3D12 renderer, no AMD driver) gives 0 wrong pixels. So XeSS and NUE's call are right and that GPU / driver computes XeSS's kernels wrong.
    // Other non-Intel GPUs are untested: XeSS is offered on Intel GPUs only; tools/upscale/xess_d3d12_check.cpp checks any GPU.
    if (f.vendor != kPciIntel) {
        std::snprintf(info->reason, sizeof(info->reason), "Intel GPUs only: XeSS computed wrong pixels on the AMD driver tested (Vega)");
        return;
    }
    Runtime& r = rt();
    std::lock_guard<std::mutex> lock(r.m);
    if (!load_locked(r)) {
        std::snprintf(info->reason, sizeof(info->reason), "%s", r.why);
        return;
    }
    if (r.GetVersion) {
        xess_version_t v = {};
        if (r.GetVersion(&v) == XESS_RESULT_SUCCESS) std::snprintf(info->version, sizeof(info->version), "%u.%u.%u", unsigned(v.major), unsigned(v.minor), unsigned(v.patch));
    }
    info->available = NUE_TRUE;
    std::snprintf(info->reason, sizeof(info->reason), "needs depth, motion vectors, jitter; GPU support checked on first use");
#elif defined(_WIN32)
    (void)f;
    std::snprintf(info->reason, sizeof(info->reason), "libnue built without the graphics module (NUE_WITH_GFX=OFF)");
#else
    (void)f;
    std::snprintf(info->reason, sizeof(info->reason), "XeSS is wired for Windows (Direct3D 12) only");
#endif
}

nue_result check_desc(const nue_upscale_desc* desc) {
    if (desc->flags & NUE_UPSCALE_LOW_RES_MOTION)   // upscale.h: this flag says the motion vectors are at the OUTPUT size (XeSS's HIGH_RES_MV; not wired)
        return nuei::fail(NUE_ERR_UNSUPPORTED, "XeSS: motion vectors at the output size are not wired");
    return NUE_OK;
}

nue_result xess_create(nue_gfx gfx, const nue_upscale_desc* desc, int32_t rw, int32_t rh, void** out) {
    const nue_result r = check_desc(desc);
    if (NUE_FAILED(r)) return r;
#if NUE_XESS_ENABLED
    {
        Runtime& rtm = rt();
        std::lock_guard<std::mutex> lock(rtm.m);
        if (!load_locked(rtm)) return nuei::fail(NUE_ERR_UNSUPPORTED, "XeSS: %s", rtm.why);
    }
    auto* im = new Impl();
    im->gfx = gfx;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    im->ctx = std::make_shared<Context>();
    im->ctx->desc = *desc;
    *out = im;
    return NUE_OK;
#else
    (void)gfx;
    (void)rw;
    (void)rh;
    (void)out;
    return nuei::fail(NUE_ERR_UNSUPPORTED, "upscaler '%s': Windows Direct3D 12 with libxess.dll only", nue_upscaler_name(desc->upscaler));
#endif
}

void xess_destroy(void* impl) {
    auto* im = static_cast<Impl*>(impl);
    if (!im) return;
#if NUE_XESS_ENABLED
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_retired.push_back(im->ctx);   // destroyed by a later native pass; the bgfx objects stay until bgfx shuts down unless destroyed on the render thread
    }
#endif
    delete im;
}

nue_result xess_configure(void* impl, const nue_upscale_desc* desc, int32_t rw, int32_t rh) {
    auto* im = static_cast<Impl*>(impl);
    const nue_result r = check_desc(desc);
    if (NUE_FAILED(r)) return r;
    im->desc = *desc;
    im->render_w = rw;
    im->render_h = rh;
    im->reset_next = true;
#if NUE_XESS_ENABLED
    {   // XeSS's Init must not run while its command lists are pending: a new context instead, the old one retired
        std::lock_guard<std::mutex> lock(g_mutex);
        g_retired.push_back(im->ctx);
    }
    im->ctx = std::make_shared<Context>();
    im->ctx->desc = *desc;
#endif
    return NUE_OK;
}

nue_result xess_dispatch(void* impl, const nue_upscale_inputs* in) {
    auto* im = static_cast<Impl*>(impl);
#if NUE_XESS_ENABLED
    nue_gfx_native n;
    std::memset(&n, 0, sizeof(n));
    n.struct_size = sizeof(n);
    if (NUE_FAILED(nue_gfx_get_native(im->gfx, &n)) || !n.bgfx_initialized || n.renderer != NUE_RENDERER_D3D12) return NUE_OK_NOOP;
    if (im->ctx->failed) return nuei::fail(NUE_ERR_UNSUPPORTED, "XeSS: %s", im->ctx->why);
    const int32_t rw = im->render_w, rh = im->render_h, ow = im->desc.output_width, oh = im->desc.output_height;
    if (in->output_x + ow > 65535 || in->output_y + oh > 65535) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: destination rectangle out of range");
    if (in->exposure != NUE_UPSCALE_NO_TEXTURE || in->reactive != NUE_UPSCALE_NO_TEXTURE)
        return nuei::fail(NUE_ERR_UNSUPPORTED, "XeSS: exposure / reactive textures are not wired (use exposure_value or NUE_UPSCALE_AUTO_EXPOSURE)");
    Gpu& g = im->gpu;
    if (g.ready && g.generation != n.generation) g = Gpu();
    if (!g.ready) {
        if (!create_gpu(g)) return nuei::fail(NUE_ERR_UNSUPPORTED, "XeSS: cannot create its copy program");
        g.generation = n.generation;
        g.ready = true;
    }
    bgfx::TextureFormat::Enum fmt = output_format_for(im->gfx, in->color);
    if ((bgfx::getCaps()->formats[fmt] & BGFX_CAPS_FORMAT_TEXTURE_IMAGE_WRITE) == 0) fmt = bgfx::TextureFormat::RGBA16F;
    if (g.ow != ow || g.oh != oh || g.out_format != fmt) {
        if (bgfx::isValid(g.out)) bgfx::destroy(g.out);
        g.out = bgfx::createTexture2D(uint16_t(ow), uint16_t(oh), false, 1, fmt, BGFX_TEXTURE_COMPUTE_WRITE | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
        g.ow = ow;
        g.oh = oh;
        g.out_format = fmt;
        im->reset_next = true;
        if (!bgfx::isValid(g.out)) return nuei::fail(NUE_ERR_OUT_OF_MEMORY, "XeSS: cannot create its %dx%d output", ow, oh);
    }
    auto* pd = new PassData();
    pd->ctx = im->ctx;
    pd->color = in->color;
    pd->depth = in->depth;
    pd->motion = in->motion;
    pd->output = g.out.idx;
    pd->rw = in->color_width > 0 ? in->color_width : rw;
    pd->rh = in->color_height > 0 ? in->color_height : rh;
    pd->ow = ow;
    pd->oh = oh;
    pd->jx = in->jitter_x;
    pd->jy = in->jitter_y;
    pd->exposure = in->exposure_value > 0.0f ? in->exposure_value : 1.0f;
    pd->reset = im->reset_next || (in->flags & NUE_UPSCALE_RESET_HISTORY) != 0;
    if (NUE_FAILED(nue_gfx_schedule_native_pass(im->gfx, kViewPass, native_pass, pd))) {
        delete pd;
        return nuei::fail(NUE_ERR_UNSUPPORTED, "XeSS: the gfx module cannot run a native Direct3D 12 pass here");
    }
    im->reset_next = false;
    bgfx::FrameBufferHandle target = BGFX_INVALID_HANDLE;
    if (in->output != NUE_UPSCALE_OUTPUT_BACKBUFFER) {
        const bgfx::TextureHandle ot = {uint16_t(in->output)};
        target = bgfx::createFrameBuffer(1, &ot, false);
        if (!bgfx::isValid(target)) return nuei::fail(NUE_ERR_INVALID_ARGUMENT, "nue_upscale_dispatch: output texture %u is not a render target", in->output);
    }
    const float params[12] = {float(ow), float(oh), 1.0f / float(ow), 1.0f / float(oh), float(ow), float(oh), 1.0f, 1.0f, 0.0f, 1.0f, 0.0f, 0.0f};
    bgfx::setViewName(kViewCopy, "nue xess copy");
    bgfx::setViewRect(kViewCopy, uint16_t(in->output_x), uint16_t(in->output_y), uint16_t(ow), uint16_t(oh));
    bgfx::setViewFrameBuffer(kViewCopy, target);
    bgfx::setViewClear(kViewCopy, BGFX_CLEAR_NONE);
    bgfx::setViewTransform(kViewCopy, nullptr, nullptr);
    bgfx::setUniform(g.u_params, params, 3);
    bgfx::setTexture(0, g.s_color, g.out, kPointClamp);
    bgfx::setVertexBuffer(0, g.vb);
    bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
    bgfx::submit(kViewCopy, g.copy);
    if (bgfx::isValid(target)) bgfx::destroy(target);
    ++im->frames;
    return NUE_OK;
#else
    (void)im;
    (void)in;
    return NUE_ERR_UNSUPPORTED;
#endif
}

nue_result xess_stats(void* impl, nue_upscale_stats* out) {
    out->frames_rendered = static_cast<Impl*>(impl)->frames;
    return NUE_OK;
}

// NUE's shared factors equal XeSS's legacy ones (xessForceLegacyScaleFactors): no per-provider table.

}  // namespace

extern const nue_upscaler_ops kXess;
const nue_upscaler_ops kXess = {sizeof(nue_upscaler_ops), NUE_UPSCALER_XESS, "XeSS", xess_probe, xess_create, xess_destroy, xess_configure, xess_dispatch,
                                xess_stats, nullptr};

}  // namespace nueup
