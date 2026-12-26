// The bgfx half of nue_gfx (compiled with NUE_WITH_GFX): bgfx::init / reset / frame / shutdown for a context in MANAGED mode, the bgfx callback that routes
// bgfx's log, fatal errors (device lost), shader/pipeline cache and screenshots into the engine, and the capability mapping (bgfx caps -> nue_gfx_caps,
// nue_gpu_caps, nue_tex_caps). Everything here runs on the render thread (the thread that created the context) except the callback, which bgfx may call
// from its own render thread. Threading and lifecycle rules: include/nue/gfx.h and docs/GFX.md.
#include "gfx_internal.h"

#include <bgfx/bgfx.h>
#include <bgfx/nue_native.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace nuei::gfxi;

bgfx::RendererType::Enum to_bgfx(nue_renderer r) {
    switch (r) {
        case NUE_RENDERER_NOOP: return bgfx::RendererType::Noop;
        case NUE_RENDERER_D3D11: return bgfx::RendererType::Direct3D11;
        case NUE_RENDERER_D3D12: return bgfx::RendererType::Direct3D12;
        case NUE_RENDERER_VULKAN: return bgfx::RendererType::Vulkan;
        case NUE_RENDERER_METAL: return bgfx::RendererType::Metal;
        case NUE_RENDERER_OPENGL: return bgfx::RendererType::OpenGL;
        case NUE_RENDERER_GLES: return bgfx::RendererType::OpenGLES;
        default: return bgfx::RendererType::Count;
    }
}

// ---- the callback -------------------------------------------------------------------------------------------------------------------------

struct Impl;
struct Callback final : bgfx::CallbackI {
    Impl* owner = nullptr;
    void fatal(const char* file, uint16_t line, bgfx::Fatal::Enum code, const char* str) override;
    void traceVargs(const char* file, uint16_t line, const char* format, va_list args) override;
    void profilerBegin(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerBeginLiteral(const char*, uint32_t, const char*, uint16_t) override {}
    void profilerEnd() override {}
    uint32_t cacheReadSize(uint64_t id) override;
    bool cacheRead(uint64_t id, void* data, uint32_t size) override;
    void cacheWrite(uint64_t id, const void* data, uint32_t size) override;
    void screenShot(const char* path, uint32_t w, uint32_t h, uint32_t pitch, bgfx::TextureFormat::Enum fmt, const void* data, uint32_t size, bool yflip) override;
    void captureBegin(uint32_t, uint32_t, uint32_t, bgfx::TextureFormat::Enum, bool) override {}
    void captureEnd() override {}
    void captureFrame(const void*, uint32_t) override {}
    std::vector<uint8_t> cached;                // the cache entry cacheReadSize found, for the cacheRead that follows
    uint64_t cached_id = 0;
};

struct Impl {
    nue_gfx g = nullptr;
    Callback callback;
    bgfx::RendererType::Enum type = bgfx::RendererType::Noop;
    uint32_t swap_flags = 0;
    uint64_t native_nwh = 0;                    // the handle bgfx was initialised with: a different one after a surface re-creation means a new device
    std::mutex capture_m;
    nue_gfx_capture_fn capture_fn = nullptr;
    void* capture_ud = nullptr;
    std::vector<uint8_t> scratch;
    // frame timing log (config gfx.stats_interval = frames per line, 0 = off): sums over the interval, read from bgfx::getStats after each bgfx::frame
    uint32_t stats_interval = 0, stats_frames = 0;
    double st_gpu_sum = 0, st_gpu_max = 0, st_render_sum = 0, st_render_max = 0, st_api_sum = 0, st_api_max = 0, st_wait_render_sum = 0, st_wait_submit_sum = 0;
    uint64_t st_draws = 0, st_gpu_frames = 0;
    uint64_t st_passes = 0, st_same = 0, st_cload = 0, st_cclear = 0, st_dload = 0, st_dstored = 0, st_kpix = 0, st_sload = 0;      // Vulkan render passes (bgfx patch), sums
    bool backbuffer_depth = true;                                       // the window has a depth-stencil buffer (config gfx.backbuffer_depth)
    uint64_t st_draw_work[13] = {};                                     // bgfx::nue::DrawStats, sums, in the order of its fields
    bool prerotate = false;                                             // config gfx.vk_prerotate: Vulkan swap chain in the panel's orientation (bgfx patch)
    uint32_t prerotate_sim = 0;                                         // config gfx.vk_prerotate_simulate (90, 180, 270): tests on a surface that is never rotated
    uint32_t rotation_logged = 0;
    // config gfx.pass_times = K: with gfx.stats_interval, the K render passes that cost the most GPU time (Vulkan timestamps around every pass, bgfx patch)
    struct PassSum { uint64_t ns = 0, max_ns = 0; uint32_t frames = 0; bgfx::nue::PassTime last = {}; };
    uint32_t pass_times = 0, pass_serial = 0, pass_frames = 0, swap_chains_logged = 0, images_logged = 0, rt_images_logged = 0;
    uint64_t image_pixels_logged = 0;
    uint64_t pass_span_ns = 0, pass_sum_ns = 0;
    std::vector<PassSum> pass_sums;
};

Impl* impl_of(nue_gfx g) { return static_cast<Impl*>(g->impl); }

void Callback::fatal(const char* file, uint16_t line, bgfx::Fatal::Enum code, const char* str) {
    NUE_LOGE("bgfx", "fatal (%d) %s:%u: %s", int(code), file ? file : "?", unsigned(line), str ? str : "");
    if (code == bgfx::Fatal::DeviceLost && owner) on_device_lost(owner->g);
    // Other codes: the failing object is missing from the picture; bgfx's own default would abort the process, which is worse for a game than a missing texture.
}

void Callback::traceVargs(const char* file, uint16_t line, const char* format, va_list args) {
    char buffer[1024];
    std::vsnprintf(buffer, sizeof buffer, format, args);
    size_t n = std::strlen(buffer);
    while (n && (buffer[n - 1] == '\n' || buffer[n - 1] == '\r')) buffer[--n] = 0;
    for (char* p = buffer; *p; ++p) if (*p == '\n' || *p == '\r') *p = ' ';
    if (!n) return;
    // bgfx labels its own trace with the source line; warnings and errors of the backends are worth a warning, the rest is debug noise
    const bool bad = std::strstr(buffer, "rror") || std::strstr(buffer, "FAILED") || std::strstr(buffer, "ailed");
    (void)file; (void)line;
    if (bad) NUE_LOGW("bgfx", "%s", buffer); else NUE_LOGD("bgfx", "%s", buffer);
}

// Cache entries are files <id as 16 hex digits>.bin in the shader cache directory (pipeline caches, driver program binaries); a short header guards them.
std::string cache_path(Impl* o, uint64_t id) {
    if (!o) return std::string();
    char name[48];
    std::snprintf(name, sizeof name, "bgfx_%016llx.bin", static_cast<unsigned long long>(id));
    return shader_cache_file(o->g, name);
}

// bgfx asks for the size and then for the data, on its render thread: the file is read at the first question and handed over at the second, so it is opened once.
uint32_t Callback::cacheReadSize(uint64_t id) {
    cached.clear();
    const std::string p = cache_path(owner, id);
    if (p.empty()) return 0;
    std::FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) return 0;
    uint8_t buffer[16384];
    while (const size_t got = std::fread(buffer, 1, sizeof buffer, f)) cached.insert(cached.end(), buffer, buffer + got);
    std::fclose(f);
    cached_id = id;
    return uint32_t(cached.size());
}

bool Callback::cacheRead(uint64_t id, void* data, uint32_t size) {
    if (cached.empty() || cached_id != id || cached.size() != size) return false;
    std::memcpy(data, cached.data(), size);
    return true;
}

void Callback::cacheWrite(uint64_t id, const void* data, uint32_t size) {
    const std::string p = cache_path(owner, id);
    if (p.empty()) return;
    const std::string tmp = p + ".tmp";                 // written beside and renamed: a crash never leaves a half file under the real name
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return;
    const bool ok = std::fwrite(data, 1, size, f) == size;
    std::fclose(f);
    if (!ok || std::rename(tmp.c_str(), p.c_str()) != 0) std::remove(tmp.c_str());
}

void Callback::screenShot(const char*, uint32_t w, uint32_t h, uint32_t pitch, bgfx::TextureFormat::Enum fmt, const void* data, uint32_t size, bool yflip) {
    nue_gfx_capture_fn fn;
    void* ud;
    {
        std::lock_guard<std::mutex> lock(owner->capture_m);
        fn = owner->capture_fn; ud = owner->capture_ud;
        owner->capture_fn = nullptr;                     // one shot
    }
    if (!fn || !data) return;
    // hand out BGRA8 with the top row first, whatever bgfx read back
    const bool rgba = fmt == bgfx::TextureFormat::RGBA8;
    if (!rgba && fmt != bgfx::TextureFormat::BGRA8) { NUE_LOGW("gfx", "capture: unsupported read-back format %d", int(fmt)); return; }
    std::vector<uint8_t> out(size_t(w) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* src = static_cast<const uint8_t*>(data) + size_t(yflip ? h - 1 - y : y) * pitch;
        uint8_t* dst = out.data() + size_t(y) * w * 4;
        std::memcpy(dst, src, size_t(w) * 4);
        if (rgba) for (uint32_t x = 0; x < w; ++x) std::swap(dst[x * 4], dst[x * 4 + 2]);
    }
    (void)size;
    fn(ud, int32_t(w), int32_t(h), int32_t(w * 4), out.data());
}

// ---- helpers ------------------------------------------------------------------------------------------------------------------------------

uint32_t global_reset_flags(nue_gfx g) {
    uint32_t f = BGFX_RESET_NONE;
    if (g->applied_vsync) f |= BGFX_RESET_VSYNC;
    if (g->applied_suspended) f |= BGFX_RESET_SUSPEND;   // nue_gfx_suspend: the renderer leaves the surface alone (it may be destroyed)
    if (g->flags & NUE_GFX_MAXANISOTROPY) f |= BGFX_RESET_MAXANISOTROPY;
    return f;
}

uint32_t swap_chain_flags(nue_gfx g) {
    uint32_t f = BGFX_SWAP_CHAIN_NONE;
    const uint32_t m = g->desc.msaa_samples;
    if (m >= 16) f |= BGFX_SWAP_CHAIN_MSAA_X16; else if (m >= 8) f |= BGFX_SWAP_CHAIN_MSAA_X8; else if (m >= 4) f |= BGFX_SWAP_CHAIN_MSAA_X4; else if (m >= 2) f |= BGFX_SWAP_CHAIN_MSAA_X2;
    if (g->flags & NUE_GFX_SRGB_BACKBUFFER) f |= BGFX_SWAP_CHAIN_SRGB_BACKBUFFER;
    if (g->flags & NUE_GFX_HDR10) f |= BGFX_SWAP_CHAIN_HDR10;
    return f;
}

void choose_adapter_ids(uint16_t* vendor, uint16_t* device) {
    *vendor = BGFX_PCI_ID_NONE; *device = 0;
    nue_power_request req;
    NUE_STRUCT_INIT(&req);
    if (NUE_FAILED(nue_power_get_request(&req)) || req.gpu == NUE_GPU_DEFAULT) return;
    nue_system_info si;
    NUE_STRUCT_INIT(&si);
    if (NUE_FAILED(nue_system_get_info(&si)) || si.gpu_count < 2) return;             // a single adapter: nothing to choose
    const bool want_integrated = req.gpu == NUE_GPU_LOW_POWER;
    for (uint32_t i = 0; i < si.gpu_count && i < NUE_MAX_GPUS; ++i) {
        const nue_gpu_info& gi = si.gpus[i];
        if (gi.vendor_id && (gi.is_integrated != 0) == want_integrated) { *vendor = uint16_t(gi.vendor_id); *device = uint16_t(gi.device_id); return; }
    }
}

// ---- the backend --------------------------------------------------------------------------------------------------------------------------

bool be_renderer_compiled(nue_renderer r) {
    if (r == NUE_RENDERER_NOOP) return true;
    bgfx::RendererType::Enum list[bgfx::RendererType::Count];
    const uint8_t n = bgfx::getSupportedRenderers(uint8_t(bgfx::RendererType::Count), list);
    for (uint8_t i = 0; i < n; ++i) if (list[i] == to_bgfx(r)) return true;
    return false;
}

nue_result be_init(nue_gfx g, nue_renderer r, std::string& error) {
    nue_native_window nw;
    NUE_STRUCT_INIT(&nw);
    const bool offscreen = (g->flags & NUE_GFX_OFFSCREEN) != 0;       // no window, no swap chain: bgfx::init with a null native window handle
    const bool have_window = !offscreen && window_native(g, &nw);
    uint64_t ndt = 0, nwh = 0;
    if (r != NUE_RENDERER_NOOP && !offscreen) {
        if (!have_window) { error = "the window has no native surface (headless or dummy video driver)"; return NUE_ERR_UNSUPPORTED; }
        native_handles(nw, &ndt, &nwh);
        if (!nwh) { error = "the native window handle is empty"; return NUE_ERR_UNSUPPORTED; }
    }
    Impl* impl = new (std::nothrow) Impl();
    if (!impl) { error = "out of memory"; return NUE_ERR_OUT_OF_MEMORY; }
    impl->g = g;
    impl->callback.owner = impl;
    impl->type = to_bgfx(r);
    impl->swap_flags = swap_chain_flags(g);
    impl->native_nwh = nwh;
    impl->stats_interval = nue_config_has("gfx.stats_interval") ? uint32_t(std::max<int64_t>(0, nue_config_get_int("gfx.stats_interval", 0))) : 0;
    impl->pass_times = impl->stats_interval && r == NUE_RENDERER_VULKAN ? uint32_t(std::min<int64_t>(64, std::max<int64_t>(0, nue_config_get_int("gfx.pass_times", 0)))) : 0;
    bgfx::nue::setPassTimes(impl->pass_times != 0);
    // config gfx.vk_application_name / gfx.vk_engine_name: what VkApplicationInfo carries instead of bgfx's "bgfx" (drivers and vendor services key per-application
    // behaviour on them: a Mali platform service logs the application name with its decision about image compression for every image created)
    if (r == NUE_RENDERER_VULKAN) {
        char app[128] = "", engine[128] = "";
        size_t need = 0;
        nue_config_get_string("gfx.vk_application_name", "", app, sizeof app, &need);
        nue_config_get_string("gfx.vk_engine_name", "", engine, sizeof engine, &need);
        bgfx::nue::setVulkanApplicationInfo(app, engine);
        if (app[0] || engine[0]) NUE_LOGI("gfx", "Vulkan application name '%s', engine name '%s' (config)", app[0] ? app : "bgfx", engine[0] ? engine : "bgfx");
    }
    // config gfx.vk_swapchain_attachment_only = 1: the window's images are colour attachments only (no read back of the window: refused together with NUE_GFX_CAPTURE)
    {
        const bool only = r == NUE_RENDERER_VULKAN && !(g->flags & NUE_GFX_CAPTURE) &&
                          (nue_config_get_bool("gfx.vk_swapchain_attachment_only", NUE_FALSE) != NUE_FALSE || nue_config_get_int("gfx.vk_swapchain_attachment_only", 0) != 0);
        bgfx::nue::setVulkanSwapChainAttachmentOnly(only);
        if (only) NUE_LOGI("gfx", "Vulkan swap chain images: colour attachment only (config)");
    }
    // config gfx.anisotropy_limit = N: with NUE_GFX_MAXANISOTROPY, anisotropic samplers get at most N instead of the device's limit (16); it changes the picture, so the app decides.
    // Direct3D 11, 12 and Vulkan; gfx.vk_max_anisotropy is its name from when it was for Vulkan alone, and still is that.
    {
        int64_t limit = nue_config_get_int("gfx.anisotropy_limit", 0);
        if (limit <= 0 && r == NUE_RENDERER_VULKAN) limit = nue_config_get_int("gfx.vk_max_anisotropy", 0);
        bgfx::nue::setMaxAnisotropy(float(std::clamp<int64_t>(limit, 0, 16)));
    }

    if (g->flags & NUE_GFX_SINGLE_THREADED) bgfx::renderFrame();      // before init: no render thread, the backend runs inside bgfx::frame (the calling thread must stay the same)

    if (r == NUE_RENDERER_VULKAN) {                                     // extensions the vendor SDKs ask for (nue_gfx_add_vulkan_extension), on top of bgfx's own; an unsupported one is skipped and logged
        for (const bool device_level : {false, true})
            for (const std::string& name : extra_vulkan_extensions(device_level)) bgfx::nue::addVulkanExtension(name.c_str(), device_level);
    }

    // Vulkan swap chain pre-rotation (docs/GFX.md): the picture of a landscape game on a portrait panel is rotated by the renderer, not by the system's compositor
    if (r == NUE_RENDERER_VULKAN && !offscreen) {
        impl->prerotate = nue_config_get_bool("gfx.vk_prerotate", NUE_FALSE) != NUE_FALSE || nue_config_get_int("gfx.vk_prerotate", 0) != 0;
        const int64_t sim = nue_config_get_int("gfx.vk_prerotate_simulate", 0);
        impl->prerotate_sim = (sim == 90 || sim == 180 || sim == 270) ? uint32_t(sim) : 0;
    }
    bgfx::nue::setVulkanPrerotate(impl->prerotate, impl->prerotate_sim);
    const bool turned = impl->prerotate_sim == 90 || impl->prerotate_sim == 270;   // simulation: bgfx gets the logical size, as it does on a rotated surface

    bgfx::Init init;
    init.type = impl->type;
    choose_adapter_ids(&init.vendorId, &init.deviceId);
    init.debug = (g->flags & NUE_GFX_DEBUG) != 0;
    init.profile = false;
    init.fallback = false;                                              // the engine owns the fallback order (several candidates, config override)
    init.swapChain.nwh = reinterpret_cast<void*>(static_cast<uintptr_t>(nwh));
    init.swapChain.ndt = reinterpret_cast<void*>(static_cast<uintptr_t>(ndt));
    // bgfx's headless mode (no native window handle) wants a back buffer of 0x0: the size the context reports is only bookkeeping (nue_gfx_get_native)
    init.swapChain.width = offscreen ? 0u : uint32_t(std::max(turned ? g->applied_height : g->applied_width, 1));
    init.swapChain.height = offscreen ? 0u : uint32_t(std::max(turned ? g->applied_width : g->applied_height, 1));
    init.swapChain.flags = impl->swap_flags;
    // config gfx.backbuffer_depth = 0: an app that draws its scene into targets of its own and only copies the result to the window needs no depth-stencil buffer there (4 bytes per pixel)
    impl->backbuffer_depth = nue_config_get_bool("gfx.backbuffer_depth", NUE_TRUE) != NUE_FALSE;
    if (!impl->backbuffer_depth) init.swapChain.formatDepthStencil = bgfx::TextureFormat::Count;
    init.platformData.type = nw.kind == NUE_NATIVE_WAYLAND_SURFACE ? bgfx::NativeWindowHandleType::Wayland : bgfx::NativeWindowHandleType::Default;
    init.reset = global_reset_flags(g);
    if (g->desc.transient_vertex_mb) init.limits.minTransientVbSize = g->desc.transient_vertex_mb << 20;
    if (g->desc.transient_index_mb) init.limits.minTransientIbSize = g->desc.transient_index_mb << 20;
    if (g->desc.max_draw_calls) init.limits.numDrawCalls = g->desc.max_draw_calls;
    init.callback = &impl->callback;
    g->impl = impl;                                                     // the callback may fire during init
    if (!bgfx::init(init)) {
        g->impl = nullptr;
        delete impl;
        error = "bgfx::init failed";
        return NUE_ERR_BACKEND;
    }
    const bgfx::Caps* caps = bgfx::getCaps();
    NUE_LOGI("gfx", "bgfx initialised: %s, vendor 0x%04x device 0x%04x, max texture %u, %s", bgfx::getRendererName(caps->rendererType), unsigned(caps->vendorId),
             unsigned(caps->deviceId), unsigned(caps->limits.maxTextureSize), (caps->supported & BGFX_CAPS_RENDERER_MULTITHREADED) ? "render thread" : "single threaded");
    if (g->desc.max_texture_handles > caps->limits.maxTextures)
        NUE_LOGW("gfx", "%u texture handles were requested but bgfx was compiled for %u (NUE_GFX_MAX_TEXTURES)", g->desc.max_texture_handles, caps->limits.maxTextures);
    if (g->desc.max_buffer_handles > std::min(caps->limits.maxVertexBuffers, caps->limits.maxIndexBuffers))
        NUE_LOGW("gfx", "%u buffer handles were requested but bgfx was compiled for %u vertex / %u index buffers", g->desc.max_buffer_handles, caps->limits.maxVertexBuffers, caps->limits.maxIndexBuffers);
    if (g->desc.max_framebuffer_handles > caps->limits.maxFrameBuffers)
        NUE_LOGW("gfx", "%u framebuffer handles were requested but bgfx was compiled for %u", g->desc.max_framebuffer_handles, caps->limits.maxFrameBuffers);
    return NUE_OK;
}

void be_shutdown(nue_gfx g) {
    Impl* impl = impl_of(g);
    if (!impl) return;
    bgfx::shutdown();
    g->impl = nullptr;
    delete impl;
    std::lock_guard<std::mutex> lock(g->m);
    g->bgfx_initialized = false;
}

nue_result be_reset(nue_gfx g, bool surface_changed) {
    Impl* impl = impl_of(g);
    if (surface_changed) {
        // bgfx keeps the window handle it was initialised with. When the native window really changed (Android/iOS surface re-created) the swap chain cannot
        // be re-pointed, so the device is rebuilt: everything created on it is gone (generation + NOTIFY_DEVICE_RESET tell the client).
        nue_native_window nw;
        uint64_t ndt = 0, nwh = 0;
        if (window_native(g, &nw)) native_handles(nw, &ndt, &nwh);
        if (nwh && nwh != impl->native_nwh) {
            NUE_LOGI("gfx", "the native window changed: recreating the device");
            const nue_renderer r = g->renderer;
            be_shutdown(g);
            std::string err;
            const nue_result ir = be_init(g, r, err);
            if (NUE_FAILED(ir)) return nuei::fail(ir, "recreating the device after a surface change failed: %s", err.c_str());
            { std::lock_guard<std::mutex> lock(g->m); g->bgfx_initialized = true; g->generation++; }
            return NUE_OK;
        }
    }
    bgfx::SwapChain sc;
    const bool offscreen = (g->flags & NUE_GFX_OFFSCREEN) != 0;
    const bool turned = impl->prerotate_sim == 90 || impl->prerotate_sim == 270;
    sc.width = offscreen ? 0u : uint32_t(std::max(turned ? g->applied_height : g->applied_width, 1));
    sc.height = offscreen ? 0u : uint32_t(std::max(turned ? g->applied_width : g->applied_height, 1));
    sc.flags = impl->swap_flags;
    if (!impl->backbuffer_depth) sc.formatDepthStencil = bgfx::TextureFormat::Count;
    bgfx::reset(global_reset_flags(g), &sc);
    return NUE_OK;
}

// A short name for the formats a render target has (the number for the rest).
std::string format_name(uint8_t format) {
    switch (bgfx::TextureFormat::Enum(format)) {
        case bgfx::TextureFormat::RGBA8: return "RGBA8";
        case bgfx::TextureFormat::BGRA8: return "BGRA8";
        case bgfx::TextureFormat::RGB10A2: return "RGB10A2";
        case bgfx::TextureFormat::RGBA16F: return "RGBA16F";
        case bgfx::TextureFormat::RGBA16: return "RGBA16";
        case bgfx::TextureFormat::RGBA32F: return "RGBA32F";
        case bgfx::TextureFormat::RG11B10F: return "RG11B10F";
        case bgfx::TextureFormat::R5G6B5: return "R5G6B5";
        case bgfx::TextureFormat::R8: return "R8";
        case bgfx::TextureFormat::RG8: return "RG8";
        case bgfx::TextureFormat::R16F: return "R16F";
        case bgfx::TextureFormat::RG16F: return "RG16F";
        case bgfx::TextureFormat::R32F: return "R32F";
        case bgfx::TextureFormat::D16: return "D16";
        case bgfx::TextureFormat::D24: return "D24";
        case bgfx::TextureFormat::D24S8: return "D24S8";
        case bgfx::TextureFormat::D32: return "D32";
        case bgfx::TextureFormat::D32F: return "D32F";
        case bgfx::TextureFormat::D0S8: return "S8";
        default: return "format " + std::to_string(unsigned(format));
    }
}

// gfx.pass_times = K: the K render passes with the largest average GPU time of the interval, one line each. A pass is named by its position in the frame and its first
// view; the positions are stable while the frame keeps its structure (a pass that only some frames have shifts the ones after it: "in N of M frames" shows it).
void log_pass_times(Impl* impl) {
    const double frames = double(impl->pass_frames);
    const double sum_ms = double(impl->pass_sum_ns) / frames / 1e6, span_ms = double(impl->pass_span_ns) / frames / 1e6;
    std::vector<uint32_t> order(impl->pass_sums.size());
    for (uint32_t i = 0; i < order.size(); ++i) order[i] = i;
    const auto avg = [&](uint32_t i) { const Impl::PassSum& s = impl->pass_sums[i]; return s.frames ? double(s.ns) / frames : 0.0; };   // over all frames: a pass in half of them costs half
    std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return avg(a) > avg(b); });
    NUE_LOGI("gfx", "GPU time per render pass (Vulkan timestamps, %u frames): %.2f ms in %zu passes, %.2f ms from the begin of the first pass to the end of the last (the rest: blits, compute, native passes, waiting); the %u most expensive:",
             impl->pass_frames, sum_ms, impl->pass_sums.size(), span_ms, std::min<uint32_t>(impl->pass_times, uint32_t(order.size())));
    for (uint32_t k = 0; k < order.size() && k < impl->pass_times; ++k) {
        const Impl::PassSum& s = impl->pass_sums[order[k]];
        const bgfx::nue::PassTime& t = s.last;
        const bool window = t.framebuffer == UINT16_MAX;
        std::string target = window ? std::string("the window") : "framebuffer " + std::to_string(unsigned(t.framebuffer));
        std::string formats = t.numColor ? format_name(t.colorFormat) : std::string("no colour");
        if (t.numColor > 1) formats += " x" + std::to_string(unsigned(t.numColor));
        if (t.depthFormat != uint8_t(bgfx::TextureFormat::Count)) formats += " + " + format_name(t.depthFormat); else if (window) formats += " + the window's depth";
        const char* colour = !t.numColor ? "" : (t.flags & BGFX_CLEAR_COLOR) ? "colour cleared" : (t.flags & 0x2000) ? "colour not loaded" : "colour LOADED";
        const bool has_depth = window || t.depthFormat != uint8_t(bgfx::TextureFormat::Count);
        const char* depth = !has_depth ? "" : (t.flags & BGFX_CLEAR_DEPTH) ? ", depth cleared" : (t.flags & 0x4000) ? ", depth not loaded" : ", depth LOADED";
        const char* store = !has_depth ? "" : (t.flags & BGFX_CLEAR_DISCARD_DEPTH) ? ", depth not written back" : ", depth WRITTEN BACK";
        NUE_LOGI("gfx", "  pass %u (first view %u): %.2f ms avg, %.2f max, in %u of %u frames; %s %ux%u %s; %u draws, %u anisotropic texture bindings; %s%s%s; starts %.2f ms into the frame",
                 order[k], unsigned(t.view), avg(order[k]) / 1e6, double(s.max_ns) / 1e6, s.frames, impl->pass_frames, target.c_str(), unsigned(t.width), unsigned(t.height), formats.c_str(),
                 unsigned(t.draws), unsigned(t.anisoBinds), colour, depth, store, double(t.startNs) / 1e6);
    }
}

// With gfx.stats_interval = N the backend logs one line every N frames: average and worst GPU time of the frame (bgfx timestamp queries, 0 when the driver has none),
// bgfx render thread CPU time (recording the frame into Vulkan / Direct3D), time between two bgfx::frame calls (what the game loop sees), and how long frame() waited
// for the render thread and the render thread for the API thread. The figures lag the frame being submitted by a frame or two.
uint32_t be_frame(nue_gfx g) {
    const uint32_t n = bgfx::frame();
    Impl* impl = impl_of(g);
    if (impl && (impl->prerotate || impl->prerotate_sim)) {
        const uint32_t rotation = bgfx::nue::getVulkanRotation() + 1;       // +1: 0 means that nothing was logged yet
        if (rotation != impl->rotation_logged) {
            impl->rotation_logged = rotation;
            NUE_LOGI("gfx", "Vulkan swap chain pre-rotation: %u degrees%s", rotation - 1, impl->prerotate_sim ? " (simulated)" : "");
        }
    }
    if (impl && impl->stats_interval) {
        if (const bgfx::Stats* st = bgfx::getStats()) {
            const double cpu = st->cpuTimerFreq ? 1000.0 / double(st->cpuTimerFreq) : 0.0;
            const double gpu = st->gpuTimerFreq ? 1000.0 * double(st->gpuTimeEnd - st->gpuTimeBegin) / double(st->gpuTimerFreq) : 0.0;
            const double render = cpu * double(st->cpuTimeEnd - st->cpuTimeBegin);
            const double api = cpu * double(st->cpuTimeFrame);
            if (gpu > 0) { impl->st_gpu_sum += gpu; impl->st_gpu_max = std::max(impl->st_gpu_max, gpu); ++impl->st_gpu_frames; }
            impl->st_render_sum += render; impl->st_render_max = std::max(impl->st_render_max, render);
            impl->st_api_sum += api; impl->st_api_max = std::max(impl->st_api_max, api);
            impl->st_wait_render_sum += cpu * double(st->waitRender);
            impl->st_wait_submit_sum += cpu * double(st->waitSubmit);
            impl->st_draws += st->numDraw;
            bgfx::nue::PassStats ps;
            if (bgfx::nue::getPassStats(&ps)) { impl->st_passes += ps.passes; impl->st_same += ps.sameTarget; impl->st_cload += ps.colorLoaded; impl->st_cclear += ps.colorCleared; impl->st_dload += ps.depthLoaded; impl->st_dstored += ps.depthStored; impl->st_kpix += ps.pixels; impl->st_sload += ps.stencilLoaded; }
            bgfx::nue::DrawStats ds;
            static_assert(sizeof ds == 13 * sizeof(uint32_t), "st_draw_work has one sum per field");
            if (bgfx::nue::getDrawStats(&ds)) { uint32_t v[13]; std::memcpy(v, &ds, sizeof ds); for (int i = 0; i < 13; ++i) impl->st_draw_work[i] += v[i]; }
        }
        if (impl->pass_times) {                                             // one frame of pass times, if a new one came back
            bgfx::nue::PassTime times[96];
            uint32_t serial = 0;
            uint64_t span = 0;
            const uint32_t count = std::min<uint32_t>(96, bgfx::nue::getPassTimes(times, 96, &serial, &span));
            if (count && serial != impl->pass_serial) {
                impl->pass_serial = serial;
                if (impl->pass_sums.size() < count) impl->pass_sums.resize(count);
                for (uint32_t i = 0; i < count; ++i) {
                    Impl::PassSum& sum = impl->pass_sums[i];
                    sum.ns += times[i].gpuNs; sum.max_ns = std::max(sum.max_ns, times[i].gpuNs); ++sum.frames; sum.last = times[i];
                    impl->pass_sum_ns += times[i].gpuNs;
                }
                impl->pass_span_ns += span;
                ++impl->pass_frames;
            }
        }
        if (++impl->stats_frames >= impl->stats_interval) {
            const double f = double(impl->stats_frames);
            NUE_LOGI("gfx", "frame stats (%u frames): GPU %.2f ms avg / %.2f max (%llu samples), render thread %.2f avg / %.2f max, bgfx::frame interval %.2f avg / %.2f max, frame() waited %.2f for the render thread, render thread waited %.2f for the API thread, %.0f draws per frame",
                     impl->stats_frames, impl->st_gpu_frames ? impl->st_gpu_sum / double(impl->st_gpu_frames) : 0.0, impl->st_gpu_max, (unsigned long long)impl->st_gpu_frames,
                     impl->st_render_sum / f, impl->st_render_max, impl->st_api_sum / f, impl->st_api_max, impl->st_wait_render_sum / f, impl->st_wait_submit_sum / f, double(impl->st_draws) / f);
            if (impl->st_passes) NUE_LOGI("gfx", "render passes per frame (Vulkan): %.1f begun, %.1f of them again on the same target as the pass before (rectangle change, blit, compute), colour loaded %.1f / cleared %.1f, depth loaded %.1f, stencil loaded under a cleared depth %.1f, depth written back %.1f, %.1f Mpixels of attachments", double(impl->st_passes) / f, double(impl->st_same) / f, double(impl->st_cload) / f, double(impl->st_cclear) / f, double(impl->st_dload) / f, double(impl->st_sload) / f, double(impl->st_dstored) / f, double(impl->st_kpix) / f / 1000.0);
            if (g->renderer == NUE_RENDERER_VULKAN) {
                const uint64_t* w = impl->st_draw_work;
                NUE_LOGI("gfx", "draw work per frame (Vulkan): constants %.0f blocks written (%.2f MB), %.0f used again; descriptor sets %.0f made, %.0f bound; %.0f vertex buffer binds, %.0f pipeline binds, %.0f depth bias changes; %.1f buffer updates with %.1f barriers between them; in this interval: %llu pipelines made (%llu new to the shader cache), %llu texture views made",
                         double(w[0]) / f, double(w[2]) / f / 1e6, double(w[1]) / f, double(w[3]) / f, double(w[4]) / f, double(w[5]) / f, double(w[6]) / f, double(w[7]) / f, double(w[11]) / f, double(w[12]) / f,
                         (unsigned long long)w[8], (unsigned long long)w[9], (unsigned long long)w[10]);
                bgfx::nue::SwapChainInfo sc = {};
                bgfx::nue::getSwapChainInfo(&sc);
                static const char* const kPresentMode[] = {"immediate", "mailbox", "FIFO", "FIFO relaxed"};
                NUE_LOGI("gfx", "swap chains created in this interval (Vulkan): %u (%u since the device was created); the current one: %ux%u, %u images, present mode %s, pre-rotated %u degrees, image usage 0x%x",
                         sc.creations - impl->swap_chains_logged, sc.creations, sc.width, sc.height, sc.images, sc.presentMode < 4 ? kPresentMode[sc.presentMode] : "other", sc.rotation, sc.usage);
                impl->swap_chains_logged = sc.creations;
                bgfx::nue::ImageCreations ic = {};
                bgfx::nue::getImageCreations(&ic);
                NUE_LOGI("gfx", "Vulkan images created in this interval: %u (%u of them render targets), %.2f Mpixels; %u since the device was created", ic.images - impl->images_logged,
                         ic.renderTargets - impl->rt_images_logged, double(ic.pixels - impl->image_pixels_logged) / 1e6, ic.images);
                impl->images_logged = ic.images; impl->rt_images_logged = ic.renderTargets; impl->image_pixels_logged = ic.pixels;
            }
            if (impl->pass_times && impl->pass_frames) log_pass_times(impl);
            impl->pass_sums.clear(); impl->pass_frames = 0; impl->pass_span_ns = impl->pass_sum_ns = 0;
            impl->stats_frames = 0; impl->st_gpu_sum = impl->st_gpu_max = impl->st_render_sum = impl->st_render_max = impl->st_api_sum = impl->st_api_max = 0;
            impl->st_wait_render_sum = impl->st_wait_submit_sum = 0; impl->st_draws = 0; impl->st_gpu_frames = 0;
            impl->st_passes = impl->st_same = impl->st_cload = impl->st_cclear = impl->st_dload = impl->st_dstored = impl->st_kpix = impl->st_sload = 0;
            std::memset(impl->st_draw_work, 0, sizeof impl->st_draw_work);
        }
    }
    return n;
}

const char* adapter_name_for(uint16_t vendor, uint16_t device, char* buffer, size_t capacity) {
    buffer[0] = 0;
    nue_system_info si;
    NUE_STRUCT_INIT(&si);
    if (NUE_FAILED(nue_system_get_info(&si))) return buffer;
    const nue_gpu_info* best = nullptr;
    for (uint32_t i = 0; i < si.gpu_count && i < NUE_MAX_GPUS; ++i) {
        const nue_gpu_info& gi = si.gpus[i];
        if (gi.vendor_id == vendor && (gi.device_id == device || !best)) best = &gi;
        if (gi.vendor_id == vendor && gi.device_id == device) break;
    }
    if (!best) for (uint32_t i = 0; i < si.gpu_count && i < NUE_MAX_GPUS; ++i) if (si.gpus[i].is_default) best = &si.gpus[i];
    if (best) std::snprintf(buffer, capacity, "%s", best->name);
    return buffer;
}

nue_result be_get_caps(nue_gfx g, nue_gfx_caps* out) {
    const bgfx::Caps* caps = bgfx::getCaps();
    if (!caps) return NUE_ERR_BAD_STATE;
    std::snprintf(out->renderer_name, sizeof out->renderer_name, "%s", bgfx::getRendererName(caps->rendererType));
    adapter_name_for(caps->vendorId, caps->deviceId, out->adapter_name, sizeof out->adapter_name);
    out->max_texture_size = caps->limits.maxTextureSize;
    out->max_framebuffer_attachments = caps->limits.maxFBAttachments;
    nue_gpu_caps probe;
    NUE_STRUCT_INIT(&probe);
    nue_gpu_probe(&probe);
    out->max_anisotropy = probe.max_anisotropy ? probe.max_anisotropy : 16;
    out->compute = (caps->supported & BGFX_CAPS_COMPUTE) != 0;
    out->instancing = true;                                             // bgfx emulates instancing where the API lacks it; it has no cap bit any more
    out->texture_compare = true;
    out->hdr10 = (caps->supported & BGFX_CAPS_HDR10) != 0;
    out->occlusion_query = caps->limits.maxOcclusionQueries > 0;
    out->vendor_id = caps->vendorId;
    out->device_id = caps->deviceId;
    out->max_draw_calls = caps->limits.maxDrawCalls;
    out->max_texture_handles = caps->limits.maxTextures;
    out->max_buffer_handles = std::min(caps->limits.maxVertexBuffers, caps->limits.maxIndexBuffers);
    (void)g;
    return NUE_OK;
}

// A format family is usable when every bgfx format that belongs to it is. Families bgfx cannot express (D32F+S8, ASTC HDR) keep the probe's answer.
struct FamilyMap { nue_format_family family; std::vector<bgfx::TextureFormat::Enum> formats; };

const std::vector<FamilyMap>& family_map() {
    using F = bgfx::TextureFormat;
    static const std::vector<FamilyMap> m = [] {
        std::vector<FamilyMap> v;
        auto add = [&](nue_format_family f, std::initializer_list<bgfx::TextureFormat::Enum> l) { v.push_back({f, std::vector<bgfx::TextureFormat::Enum>(l)}); };
        add(NUE_FMT_RGBA8, {F::RGBA8}); add(NUE_FMT_BGRA8, {F::BGRA8}); add(NUE_FMT_RGB565, {F::R5G6B5}); add(NUE_FMT_RGBA4444, {F::RGBA4}); add(NUE_FMT_RGB5A1, {F::RGB5A1});
        add(NUE_FMT_R8, {F::R8}); add(NUE_FMT_RG8, {F::RG8}); add(NUE_FMT_R16F, {F::R16F}); add(NUE_FMT_RGBA16F, {F::RGBA16F}); add(NUE_FMT_RGBA32F, {F::RGBA32F});
        add(NUE_FMT_RGB10A2, {F::RGB10A2}); add(NUE_FMT_DEPTH16, {F::D16}); add(NUE_FMT_DEPTH24_STENCIL8, {F::D24S8}); add(NUE_FMT_DEPTH32F, {F::D32F});
        add(NUE_FMT_BC1, {F::BC1}); add(NUE_FMT_BC2, {F::BC2}); add(NUE_FMT_BC3, {F::BC3}); add(NUE_FMT_BC4, {F::BC4, F::BC4S}); add(NUE_FMT_BC5, {F::BC5, F::BC5S});
        add(NUE_FMT_BC6H, {F::BC6H, F::BC6HU}); add(NUE_FMT_BC7, {F::BC7});
        add(NUE_FMT_ETC1, {F::ETC1}); add(NUE_FMT_ETC2_RGB, {F::ETC2, F::ETC2A1}); add(NUE_FMT_ETC2_RGBA, {F::ETC2A});
        add(NUE_FMT_EAC_R11, {F::EACR11, F::EACR11S}); add(NUE_FMT_EAC_RG11, {F::EACRG11, F::EACRG11S});
        add(NUE_FMT_ASTC_LDR, {F::ASTC4x4, F::ASTC5x4, F::ASTC5x5, F::ASTC6x5, F::ASTC6x6, F::ASTC8x5, F::ASTC8x6, F::ASTC8x8, F::ASTC10x5, F::ASTC10x6, F::ASTC10x8,
                               F::ASTC10x10, F::ASTC12x10, F::ASTC12x12});
        add(NUE_FMT_PVRTC1, {F::PTC12, F::PTC14, F::PTC12A, F::PTC14A}); add(NUE_FMT_PVRTC2, {F::PTC22, F::PTC24}); add(NUE_FMT_ATC, {F::ATC, F::ATCE, F::ATCI});
        return v;
    }();
    return m;
}

bool is_depth_family(nue_format_family f) { return f == NUE_FMT_DEPTH16 || f == NUE_FMT_DEPTH24_STENCIL8 || f == NUE_FMT_DEPTH32F || f == NUE_FMT_DEPTH32F_STENCIL8; }

nue_result be_merge_gpu_caps(nue_gfx, nue_gpu_caps* c) {
    const bgfx::Caps* caps = bgfx::getCaps();
    if (!caps) return NUE_ERR_BAD_STATE;
    for (const FamilyMap& fm : family_map()) {
        uint32_t all = ~0u, any = 0;
        for (bgfx::TextureFormat::Enum f : fm.formats) { all &= caps->formats[f]; any |= caps->formats[f]; }
        nue_format_support s = 0;
        if (all & BGFX_CAPS_FORMAT_TEXTURE_2D) {
            s |= NUE_FMTSUP_SAMPLE | NUE_FMTSUP_MIPMAPS;
            const bool depth = is_depth_family(fm.family);
            if (!depth && fm.family != NUE_FMT_RGBA32F) s |= NUE_FMTSUP_FILTER;
            else if (c->format[fm.family] & NUE_FMTSUP_FILTER) s |= NUE_FMTSUP_FILTER;     // 32-bit float filtering: keep the platform probe's (conservative) answer
            if (all & BGFX_CAPS_FORMAT_TEXTURE_2D_SRGB) s |= NUE_FMTSUP_SRGB;
            if (any & BGFX_CAPS_FORMAT_TEXTURE_2D_EMULATED) s |= NUE_FMTSUP_EMULATED;
            if (all & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER) { s |= NUE_FMTSUP_RENDER_TARGET; if (!depth) s |= NUE_FMTSUP_BLEND; }
            if (all & BGFX_CAPS_FORMAT_TEXTURE_IMAGE_WRITE) s |= NUE_FMTSUP_STORAGE;
            if (all & (BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA | BGFX_CAPS_FORMAT_TEXTURE_MSAA)) s |= NUE_FMTSUP_MSAA;
        }
        c->format[fm.family] = s;
    }
    // D32F+S8 and ASTC HDR have no bgfx format: the probe's values stand (D32F_STENCIL8 is only usable when bgfx lists a depth format for it, which it does not)
    c->format[NUE_FMT_DEPTH32F_STENCIL8] = 0;
    c->probed = NUE_TRUE;
    c->renderer = [&] {
        switch (caps->rendererType) {
            case bgfx::RendererType::Direct3D11: return NUE_RENDERER_D3D11; case bgfx::RendererType::Direct3D12: return NUE_RENDERER_D3D12;
            case bgfx::RendererType::Vulkan: return NUE_RENDERER_VULKAN; case bgfx::RendererType::Metal: return NUE_RENDERER_METAL;
            case bgfx::RendererType::OpenGL: return NUE_RENDERER_OPENGL; case bgfx::RendererType::OpenGLES: return NUE_RENDERER_GLES;
            default: return NUE_RENDERER_NOOP;
        }
    }();
    c->max_texture_2d = c->max_texture_cube = caps->limits.maxTextureSize;
    c->max_texture_3d = c->max_texture_3d ? std::min(c->max_texture_3d, caps->limits.maxTextureSize) : std::min<uint32_t>(caps->limits.maxTextureSize, 2048);
    c->max_array_layers = caps->limits.maxTextureLayers;
    c->max_render_targets = caps->limits.maxFBAttachments;
    if (!c->max_anisotropy) c->max_anisotropy = 16;
    const bool msaa = (caps->formats[bgfx::TextureFormat::BGRA8] | caps->formats[bgfx::TextureFormat::RGBA8]) & BGFX_CAPS_FORMAT_TEXTURE_FRAMEBUFFER_MSAA;
    c->max_msaa_samples = msaa ? std::max<uint32_t>(c->max_msaa_samples, 4) : 1;     // bgfx falls back to the best the device supports
    c->compute = (caps->supported & BGFX_CAPS_COMPUTE) != 0;
    c->instancing = NUE_TRUE;
    c->texture_compare = NUE_TRUE;
    c->npot_mipmaps = NUE_TRUE;
    return NUE_OK;
}

nue_result be_get_tex_caps(nue_gfx g, nue_tex_caps* out) {
    const bgfx::Caps* caps = bgfx::getCaps();
    if (!caps) return NUE_ERR_BAD_STATE;
    uint16_t narrow[bgfx::TextureFormat::Count];                         // the texture module reads the low 16 flag bits (everything it uses)
    for (int i = 0; i < int(bgfx::TextureFormat::Count); ++i) narrow[i] = uint16_t(caps->formats[i] & 0xFFFFu);
    nue_tex_caps tc;
    NUE_STRUCT_INIT(&tc);
    nue_result r = nue_tex_caps_from_bgfx(&tc, narrow, uint32_t(bgfx::TextureFormat::Count), caps->limits.maxTextureSize);
    if (NUE_FAILED(r)) return r;
    tc.max_array_layers = caps->limits.maxTextureLayers;
    nue_gpu_caps probe;
    NUE_STRUCT_INIT(&probe);
    nue_gpu_probe(&probe);
    if (probe.max_anisotropy) tc.max_anisotropy = probe.max_anisotropy;
    tc.available_memory_bytes = probe.dedicated_memory_bytes;
    const uint32_t keep = out->struct_size ? out->struct_size : uint32_t(sizeof tc);
    std::memcpy(out, &tc, keep < sizeof tc ? keep : sizeof tc);
    out->struct_size = keep;
    (void)g;
    return r;
}

nue_result be_request_capture(nue_gfx g, nue_gfx_capture_fn fn, void* ud) {
    Impl* impl = impl_of(g);
    {
        std::lock_guard<std::mutex> lock(impl->capture_m);
        impl->capture_fn = fn; impl->capture_ud = ud;
    }
    bgfx::requestScreenShot(BGFX_INVALID_HANDLE, "nue");
    return NUE_OK;
}

// ---- native access (<bgfx/nue_native.h>, which only NUE's bgfx has; Direct3D 11, Direct3D 12 and Vulkan) -----------------------------------

bool native_renderer_type(bgfx::RendererType::Enum t) {
    return t == bgfx::RendererType::Direct3D11 || t == bgfx::RendererType::Direct3D12 || t == bgfx::RendererType::Vulkan || t == bgfx::RendererType::Metal;
}

nue_renderer from_bgfx(bgfx::RendererType::Enum t) {
    switch (t) {
        case bgfx::RendererType::Direct3D11: return NUE_RENDERER_D3D11;
        case bgfx::RendererType::Direct3D12: return NUE_RENDERER_D3D12;
        case bgfx::RendererType::Vulkan: return NUE_RENDERER_VULKAN;
        case bgfx::RendererType::Metal: return NUE_RENDERER_METAL;
        case bgfx::RendererType::OpenGL: return NUE_RENDERER_OPENGL;
        case bgfx::RendererType::OpenGLES: return NUE_RENDERER_GLES;
        default: return NUE_RENDERER_NOOP;
    }
}

nue_result be_native_texture(nue_gfx, uint32_t texture, nue_gfx_native_texture* out) {
    const bgfx::RendererType::Enum type = bgfx::getRendererType();
    if (!native_renderer_type(type)) return nuei::fail(NUE_ERR_UNSUPPORTED, "native textures exist for Direct3D 11, Direct3D 12, Vulkan and Metal only");
    if (texture >= UINT16_MAX) return nuei::fail(NUE_ERR_INVALID_HANDLE, "not a bgfx texture id");
    bgfx::nue::NativeTextureInfo info;
    if (!bgfx::nue::getNativeTextureInfo(bgfx::TextureHandle{uint16_t(texture)}, &info))
        return nuei::fail(NUE_ERR_BAD_STATE, "the native object of texture %u does not exist yet (bgfx creates it while it processes the frame that created the texture: present one frame first)", texture);
    nue_gfx_native_texture t;
    std::memset(&t, 0, sizeof t);
    t.struct_size = sizeof t;
    t.renderer = from_bgfx(type);
    t.resource = uint64_t(info.resource);
    t.native_format = info.format;
    t.state = in_native_pass() ? info.state : 0;      // the state is only meaningful, and only race free, inside the pass
    t.width = int32_t(info.width);
    t.height = int32_t(info.height);
    const uint32_t keep = out->struct_size;
    std::memcpy(out, &t, keep < sizeof t ? keep : sizeof t);
    out->struct_size = keep;
    return NUE_OK;
}

struct PassCall {
    nue_gfx g;
    nue_gfx_native_pass_fn fn;
    void* userdata;
};

void pass_trampoline(void* ud, const bgfx::nue::NativePassInfo* info) {
    std::unique_ptr<PassCall> call(static_cast<PassCall*>(ud));            // one shot
    nue_gfx_native_pass p;
    std::memset(&p, 0, sizeof p);
    p.struct_size = sizeof p;
    p.renderer = from_bgfx(info->type);
    p.device = reinterpret_cast<uint64_t>(info->device);
    p.command_list = reinterpret_cast<uint64_t>(info->commandList);
    p.queue = reinterpret_cast<uint64_t>(info->queue);
    p.vk_instance = reinterpret_cast<uint64_t>(info->vkInstance);
    p.vk_physical_device = reinterpret_cast<uint64_t>(info->vkPhysicalDevice);
    p.frame_index = info->frameIndex;
    p.reserved[0] = info->vkQueueFamily;                                  // Vulkan: family index of `queue` (documented in docs/GFX.md)
    set_in_native_pass(true);
    call->fn(call->userdata, call->g, &p);
    set_in_native_pass(false);
}

nue_result be_schedule_native_pass(nue_gfx g, uint16_t after_view, nue_gfx_native_pass_fn fn, void* userdata) {
    if (!native_renderer_type(bgfx::getRendererType())) return nuei::fail(NUE_ERR_UNSUPPORTED, "native passes exist for Direct3D 11, Direct3D 12, Vulkan and Metal only");
    std::unique_ptr<PassCall> call(new (std::nothrow) PassCall{g, fn, userdata});
    if (!call) return NUE_ERR_OUT_OF_MEMORY;
    if (!bgfx::nue::scheduleNativePass(after_view, pass_trampoline, call.get())) return nuei::fail(NUE_ERR_BUSY, "too many native passes in one frame (%u) or a bad view id", unsigned(bgfx::nue::kMaxNativePasses));
    call.release();                                                       // owned by the trampoline now
    return NUE_OK;
}

const GfxBackend g_backend = {be_renderer_compiled, be_init, be_shutdown, be_reset, be_frame, be_get_caps, be_merge_gpu_caps, be_get_tex_caps, be_request_capture,
                              be_native_texture, be_schedule_native_pass};

}  // namespace

namespace nuei {
namespace gfxi {
const GfxBackend* bgfx_backend() { return &g_backend; }
}  // namespace gfxi
}  // namespace nuei
