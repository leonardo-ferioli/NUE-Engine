/*
 * NUE engine - graphics context (nue_gfx).
 *
 * nue_gfx connects a nue_window to bgfx: it picks the renderer for the platform (Direct3D 11/12 on Windows, Vulkan on
 * Windows/Linux/Android, Metal on iOS/macOS, OpenGL ES as the fallback on mobile and Linux), initialises bgfx on the window's native
 * handle, resets it on resize / surface loss, and exposes the native handles so other modules can share the context.
 *
 * The Direct3D 9 layer (library nue_d3d9, branch claude/d3d9-bgfx-d42a87) sits ABOVE this module, not inside it: the recompiled game
 * calls a d3d9.dll-compatible API; the translator turns it into bgfx calls. The seam is deliberately small:
 *
 *   1. MANAGED mode (default): nue_gfx_create() calls bgfx::init itself. The translator then runs on the already-initialised bgfx
 *      (it needs a BgfxOptions "use existing context" flag; see docs/GFX_D3D9_SEAM.md for the exact change request).
 *   2. PREPARE mode (NUE_GFX_PREPARE_ONLY): nue_gfx_create() only chooses the renderer, validates the window/surface and keeps the
 *      lifecycle bookkeeping; the translator (or any other bgfx user) calls bgfx::init with the values from nue_gfx_get_native().
 *      This is how the current nue_d3d9 adapter works, so it is the first-supported path on Windows.
 *
 * In both modes nue_gfx keeps listeners informed (resize, surface lost/created, suspend/resume, vsync change) so the Direct3D 9
 * layer can implement IDirect3DDevice9::Reset/TestCooperativeLevel semantics from them.
 *
 * Thread rules.
 *   RENDER THREAD = the thread that called bgfx::init: in MANAGED mode the thread that calls nue_gfx_create(); in PREPARE mode whichever thread the client
 *   initialises bgfx on (for the d3d9 layer with worker_thread=1, its worker). bgfx's API may only be used from that thread (nue_gfx_take_render_thread hands it to another one). [render] functions below must
 *   be called from it: nue_gfx_create, nue_gfx_destroy, nue_gfx_present, nue_gfx_apply_pending, nue_gfx_reset_device (MANAGED mode). Every other call is
 *   [any] (resize, suspend, resume, vsync and the window events may arrive on the event thread): in MANAGED mode they only record the change and the
 *   render thread applies it in its next nue_gfx_present / nue_gfx_apply_pending (called on the render thread itself, they apply it at once).
 *   Listeners are notified synchronously on the thread that triggers the change.
 */
#ifndef NUE_GFX_H
#define NUE_GFX_H

#include "nue/base.h"
#include "nue/window.h"

#ifdef __cplusplus
extern "C" {
#endif

NUE_DEFINE_HANDLE(nue_gfx);

typedef enum nue_renderer {
    NUE_RENDERER_AUTO = 0,
    NUE_RENDERER_NOOP,                      /* no rendering: tests, servers */
    NUE_RENDERER_D3D11,
    NUE_RENDERER_D3D12,
    NUE_RENDERER_VULKAN,
    NUE_RENDERER_METAL,
    NUE_RENDERER_OPENGL,
    NUE_RENDERER_GLES
} nue_renderer;

typedef uint32_t nue_gfx_flags;
enum {
    NUE_GFX_VSYNC            = 1u << 0,
    NUE_GFX_DEBUG            = 1u << 1,     /* validation layers / debug runtime, shader debug info */
    NUE_GFX_HDR10            = 1u << 2,
    NUE_GFX_SRGB_BACKBUFFER  = 1u << 3,
    NUE_GFX_PREPARE_ONLY     = 1u << 4,     /* see header comment: do not call bgfx::init */
    NUE_GFX_SINGLE_THREADED  = 1u << 5,     /* no bgfx render thread: renderFrame() before init (deterministic, easier debugging) */
    NUE_GFX_MAXANISOTROPY    = 1u << 6,
    NUE_GFX_CAPTURE          = 1u << 7,     /* allow frame readback/screenshots */
    NUE_GFX_OFFSCREEN        = 1u << 8      /* (0.1.9) a real renderer without a window and without a swap chain (bgfx init with no native window): width and height are
                                               required, `window` and `native_window` must be NULL. For GPU tests and tools that draw into textures (frame capture, upscaler
                                               comparisons) without showing anything. nue_gfx_present submits the frame; there is no backbuffer to look at. NOOP needs no flag */
};

typedef struct nue_gfx_desc {
    uint32_t struct_size;
    nue_window window;                      /* NULL only with NUE_RENDERER_NOOP (offscreen) */
    nue_renderer renderer;                  /* AUTO: platform order (see nue_gfx_list_renderers) */
    nue_gfx_flags flags;
    int32_t width, height;                  /* backbuffer pixels; 0 = the window's pixel size (and follow it) */
    uint32_t msaa_samples;                  /* 0/1 = off; 2,4,8,16 */
    uint32_t max_texture_handles;           /* 0 = bgfx default; the Direct3D 9 layer needs 16384 (see nue_d3d9 CMake) */
    uint32_t max_buffer_handles;            /* vertex + index buffers each */
    uint32_t max_framebuffer_handles;
    uint32_t transient_vertex_mb, transient_index_mb;   /* 0 = bgfx default (~6 MB / 2 MB); the d3d9 layer uses 64 / 16 */
    const char* shader_cache_dir;           /* VFS path, e.g. "cache:shaders" (created on demand); NULL = none */
    uint32_t reserved[8];
    /* appended in 0.1.3 */
    const nue_native_window* native_window; /* instead of `window`: adopt a native window the caller owns (an HWND the game created). Never destroyed, never moved; the
                                               size comes from `width`/`height` (required) and is updated with nue_gfx_resize. NULL = use `window` */
    uint32_t max_draw_calls;                /* 0 = bgfx default */
    uint32_t reserved2[7];
} nue_gfx_desc;

typedef struct nue_gfx_native {
    uint32_t struct_size;
    nue_renderer renderer;                  /* the one actually selected (never AUTO) */
    nue_native_window window;               /* native surface handles to pass as bgfx::PlatformData.nwh / ndt */
    uint64_t context;                       /* bgfx PlatformData.context (GL context / device) or 0 */
    uint64_t backbuffer, backbuffer_ds;     /* shared render targets if the renderer provides them */
    int32_t pixel_width, pixel_height;
    nue_bool bgfx_initialized;              /* true in MANAGED mode after create, or in PREPARE mode after nue_gfx_notify_initialized */
    nue_bool single_threaded;
    /* appended in 0.1.3 */
    uint64_t platform_ndt;                  /* bgfx PlatformData.ndt for this window (X11 Display*, wl_display*, 0 elsewhere) */
    uint64_t platform_nwh;                  /* bgfx PlatformData.nwh (HWND, X11 Window id, wl_egl_window* or wl_surface*, ANativeWindow*, CAMetalLayer*...) */
    uint32_t generation;                    /* incremented every time the device was recreated (nue_gfx_reset_device): GPU objects of earlier generations are gone */
    uint32_t reserved[5];
} nue_gfx_native;

typedef struct nue_gfx_caps {
    uint32_t struct_size;
    char renderer_name[32];                 /* "Direct3D 11", "Vulkan"... */
    char adapter_name[128];
    uint32_t max_texture_size;
    uint32_t max_framebuffer_attachments;
    uint32_t max_anisotropy;
    nue_bool compute, instancing, texture_compare, hdr10, occlusion_query;
    uint32_t reserved[8];
    /* appended in 0.1.3 */
    uint32_t vendor_id, device_id;          /* PCI ids of the adapter the renderer uses, 0 unknown */
    uint32_t max_draw_calls, max_texture_handles, max_buffer_handles;
} nue_gfx_caps;

/* ---- GPU texture / limits capabilities (for nue_texture, the Direct3D 9 layer and quality policies) -------------------------------------- */

/* One entry per format family the game can ask for. Compressed block formats are families, not single formats: a family is usable when every
 * format the texture module maps to it is. Exact per-format detail lives in nue_texture (texture.h). */
typedef enum nue_format_family {
    NUE_FMT_RGBA8 = 0, NUE_FMT_BGRA8, NUE_FMT_RGB565, NUE_FMT_RGBA4444, NUE_FMT_RGB5A1, NUE_FMT_R8, NUE_FMT_RG8, NUE_FMT_R16F, NUE_FMT_RGBA16F, NUE_FMT_RGBA32F,
    NUE_FMT_RGB10A2, NUE_FMT_DEPTH16, NUE_FMT_DEPTH24_STENCIL8, NUE_FMT_DEPTH32F, NUE_FMT_DEPTH32F_STENCIL8,
    NUE_FMT_BC1, NUE_FMT_BC2, NUE_FMT_BC3, NUE_FMT_BC4, NUE_FMT_BC5, NUE_FMT_BC6H, NUE_FMT_BC7,      /* DXT1/3/5 = BC1/2/3 */
    NUE_FMT_ETC1, NUE_FMT_ETC2_RGB, NUE_FMT_ETC2_RGBA, NUE_FMT_EAC_R11, NUE_FMT_EAC_RG11,
    NUE_FMT_ASTC_LDR, NUE_FMT_ASTC_HDR, NUE_FMT_PVRTC1, NUE_FMT_PVRTC2, NUE_FMT_ATC,
    NUE_FMT_FAMILY_COUNT
} nue_format_family;

typedef uint32_t nue_format_support;
enum {
    NUE_FMTSUP_SAMPLE = 1u << 0,        /* can be sampled in shaders */
    NUE_FMTSUP_FILTER = 1u << 1,        /* linear filtering */
    NUE_FMTSUP_MIPMAPS = 1u << 2,       /* mip chains / automatic generation */
    NUE_FMTSUP_RENDER_TARGET = 1u << 3,
    NUE_FMTSUP_BLEND = 1u << 4,         /* blendable as a render target */
    NUE_FMTSUP_SRGB = 1u << 5,          /* sRGB variant exists */
    NUE_FMTSUP_STORAGE = 1u << 6,       /* compute image store */
    NUE_FMTSUP_MSAA = 1u << 7,
    NUE_FMTSUP_EMULATED = 1u << 8       /* the driver accepts the format but decompresses/transcodes at upload (e.g. ASTC or ETC2 on desktop GL): no memory saving, do not count it as one */
};

typedef struct nue_gpu_caps {
    uint32_t struct_size;
    nue_bool probed;                    /* NUE_TRUE: asked the driver/OS; NUE_FALSE: conservative per-platform assumption (no device yet) */
    nue_renderer renderer;              /* the API the answers refer to (NUE_RENDERER_AUTO when assumed) */
    nue_format_support format[NUE_FMT_FAMILY_COUNT];
    uint32_t max_texture_2d, max_texture_3d, max_texture_cube, max_array_layers, max_anisotropy, max_render_targets, max_msaa_samples;
    nue_bool unified_memory;            /* CPU and GPU share memory (phones, Apple silicon, APUs): GPU budget and RAM budget are one pool */
    nue_bool npot_mipmaps, texture_compare, compute, instancing, tessellation;
    uint64_t dedicated_memory_bytes;    /* 0 unknown */
    uint32_t reserved[8];
} nue_gpu_caps;

/* Capabilities of the GPU the engine will use, WITHOUT needing a gfx context (first run import planning, settings screens). The platform layer
 * probes the OS (DXGI, Vulkan, EGL, Metal); where it cannot, a conservative table by platform is returned with probed = NUE_FALSE. [any] */
NUE_API nue_result NUE_CALL nue_gpu_probe(nue_gpu_caps* out);
/* Capabilities as reported by the live renderer (bgfx caps merged over the probe). Needs bgfx_initialized. */
NUE_API nue_result NUE_CALL nue_gfx_get_gpu_caps(nue_gfx gfx, nue_gpu_caps* out);
NUE_API const char* NUE_CALL nue_format_family_name(nue_format_family family);

/* Renderers that are compiled in and plausible on this machine, best first; *out_count = total. [any] */
NUE_API nue_result NUE_CALL nue_gfx_list_renderers(nue_renderer* out, uint32_t capacity, uint32_t* out_count);
NUE_API const char* NUE_CALL nue_renderer_name(nue_renderer renderer);

NUE_API nue_result NUE_CALL nue_gfx_create(const nue_gfx_desc* desc, nue_gfx* out_gfx);
NUE_API void NUE_CALL nue_gfx_destroy(nue_gfx gfx);
NUE_API nue_result NUE_CALL nue_gfx_get_native(nue_gfx gfx, nue_gfx_native* out);
NUE_API nue_result NUE_CALL nue_gfx_get_caps(nue_gfx gfx, nue_gfx_caps* out);                    /* needs bgfx_initialized */
NUE_API nue_renderer NUE_CALL nue_gfx_get_renderer(nue_gfx gfx);
/* PREPARE mode: the bgfx user tells nue_gfx that bgfx::init succeeded (or shut down: initialized = false). */
NUE_API nue_result NUE_CALL nue_gfx_notify_initialized(nue_gfx gfx, nue_bool initialized);

/* Feed window events here from the event loop (or enable nue_gfx_set_auto_events) so the backbuffer follows the window:
 * PIXEL_SIZE_CHANGED -> resize; SURFACE_LOST -> suspend (swapchain released); SURFACE_CREATED/APP_RESUMED -> resume. */
NUE_API nue_result NUE_CALL nue_gfx_handle_event(nue_gfx gfx, const nue_event* event);
NUE_API nue_result NUE_CALL nue_gfx_set_auto_events(nue_gfx gfx, nue_bool enabled);               /* nue_gfx installs an event watcher; resets then happen on the producing thread's next pump */
NUE_API nue_result NUE_CALL nue_gfx_resize(nue_gfx gfx, int32_t pixel_width, int32_t pixel_height);   /* 0,0 = window pixel size */
NUE_API nue_result NUE_CALL nue_gfx_set_vsync(nue_gfx gfx, nue_bool vsync);
NUE_API nue_result NUE_CALL nue_gfx_suspend(nue_gfx gfx);                                           /* release the swapchain/surface (background) */
NUE_API nue_result NUE_CALL nue_gfx_resume(nue_gfx gfx);
/* MANAGED mode: submit the frame (bgfx::frame). Returns the frame number. PREPARE mode: NUE_ERR_BAD_STATE (the owner calls bgfx::frame). */
NUE_API nue_result NUE_CALL nue_gfx_present(nue_gfx gfx, uint32_t* out_frame_number);

/* ---- state, device reset, frame (0.1.3) ------------------------------------------------------------------------------------------------------ */

/* What a client needs to answer IDirect3DDevice9::TestCooperativeLevel: OK -> D3D_OK; SUSPENDED / DEVICE_LOST -> D3DERR_DEVICELOST; NEEDS_RESET ->
 * D3DERR_DEVICENOTRESET (call nue_gfx_reset_device, recreate the GPU objects, continue). */
typedef enum nue_gfx_state {
    NUE_GFX_STATE_OK = 0,
    NUE_GFX_STATE_SUSPENDED,                /* the surface is gone / the app is in the background: nothing is presented until nue_gfx_resume */
    NUE_GFX_STATE_DEVICE_LOST,              /* the renderer reported device removal and cannot be reset yet (still suspended) */
    NUE_GFX_STATE_NEEDS_RESET,              /* the device was lost and can be recreated now: nue_gfx_reset_device */
    NUE_GFX_STATE_ORPHANED                  /* the window was destroyed under the context: only nue_gfx_destroy is legal */
} nue_gfx_state;

NUE_API nue_gfx_state NUE_CALL nue_gfx_get_state(nue_gfx gfx);                                      /* [any] */
/* [render] MANAGED mode: shut bgfx down and initialise it again (same renderer, flags and window; re-reads the native handle). Every GPU object created
 * before is gone: native.generation increases. NUE_OK_NOOP when the state is OK and `force` is false. PREPARE mode: only clears the lost state and
 * notifies (the client owns bgfx). */
NUE_API nue_result NUE_CALL nue_gfx_reset_device(nue_gfx gfx, nue_bool force);
/* [render] Apply the resize / vsync / suspend / resume changes recorded by other threads without presenting. Returns NUE_OK_NOOP if there were none. */
/* PREPARE mode: the client owns bgfx and learned of a device loss itself (bgfx fatal callback): tell nue_gfx, which notifies the listeners and moves to
 * NEEDS_RESET. MANAGED mode reports it automatically. [any] */
NUE_API nue_result NUE_CALL nue_gfx_report_device_lost(nue_gfx gfx);
NUE_API nue_result NUE_CALL nue_gfx_apply_pending(nue_gfx gfx);
/* [render, any] MANAGED mode: the calling thread becomes the context's render thread (API 0.2.1). From then on [render] functions, nue_gfx_present and
 * nue_gfx_destroy belong to it; the previous render thread must not call them any more. The hand-over is not synchronised: the caller orders the two threads
 * (a queue, a join) so that no [render] call is running or starts on the old thread. The [any] functions keep only recording when called off the render
 * thread, so the event thread keeps working. Typical use: a game creates the context on its main thread and runs the whole drawing on a worker; at teardown
 * the worker stops and the main thread calls this again before nue_gfx_destroy. NUE_ERR_UNSUPPORTED for a PREPARE context (there the render thread is the one
 * that calls nue_gfx_notify_initialized) and for NUE_GFX_SINGLE_THREADED (bgfx then renders on the calling thread, and an OpenGL context is bound to one). */
NUE_API nue_result NUE_CALL nue_gfx_take_render_thread(nue_gfx gfx);
/* The shader cache directory resolved to a native path (created on demand), or NUE_ERR_NOT_FOUND when the descriptor had none. [any] */
NUE_API nue_result NUE_CALL nue_gfx_get_shader_cache_dir(nue_gfx gfx, char* buffer, size_t capacity, size_t* out_size);

/* Frame capture (flag NUE_GFX_CAPTURE): the callback receives the next presented frame, 4 bytes per pixel in BGRA order, top row first, `pitch` bytes
 * per row. Called from inside a later nue_gfx_present on the render thread, or from bgfx's own render thread when it has one: copy what you need. One shot. */
typedef void (NUE_CALL *nue_gfx_capture_fn)(void* userdata, int32_t width, int32_t height, int32_t pitch, const void* bgra_pixels);
NUE_API nue_result NUE_CALL nue_gfx_request_capture(nue_gfx gfx, nue_gfx_capture_fn fn, void* userdata);   /* [render] */

/* ---- GPU memory (0.1.3) -------------------------------------------------------------------------------------------------------------------------- */

/* All GPU allocations of the clients (textures, render targets, buffers) are accounted in the engine's "texture" budget (memory.h; the policy is resolved
 * from nue_memory_info and can be overridden with budget.texture.*). Ask before creating a big resource, report when it is destroyed. NUE_OK = fits and is
 * accounted; NUE_ERR_OVERFLOW = does not fit even after the eviction hooks ran (nothing accounted). [any] */
NUE_API nue_result NUE_CALL nue_gfx_memory_request(nue_gfx gfx, uint64_t bytes);
NUE_API void NUE_CALL nue_gfx_memory_report(nue_gfx gfx, int64_t delta_bytes);                      /* never fails, never evicts */
/* Eviction hook: free at least `bytes_needed` (0 = as much as is cheap) of GPU resources, report them with nue_gfx_memory_report(-freed), return the bytes
 * freed. `level` is a nue_memory_pressure value (memory.h). Called on the thread that asked or that received the pressure event, without engine locks. */
typedef uint64_t (NUE_CALL *nue_gfx_evict_fn)(void* userdata, nue_gfx gfx, uint64_t bytes_needed, uint32_t level);
NUE_API nue_result NUE_CALL nue_gfx_add_evictor(nue_gfx gfx, nue_gfx_evict_fn fn, void* userdata);
NUE_API nue_result NUE_CALL nue_gfx_remove_evictor(nue_gfx gfx, nue_gfx_evict_fn fn, void* userdata);

struct nue_tex_caps;
/* Fill the texture module's device description from the live renderer (exact per-format bgfx caps) or, before bgfx exists, from nue_gpu_probe. [any] */
NUE_API nue_result NUE_CALL nue_gfx_get_tex_caps(nue_gfx gfx, struct nue_tex_caps* out);

/* Listeners: notified synchronously on the thread that triggers the change (resize/suspend: the event thread). */
typedef enum nue_gfx_notification {
    NUE_GFX_NOTIFY_RESIZED = 1,             /* a, b = new pixel width, height */
    NUE_GFX_NOTIFY_VSYNC_CHANGED,           /* a = 0/1 */
    NUE_GFX_NOTIFY_SUSPENDED,
    NUE_GFX_NOTIFY_RESUMED,
    NUE_GFX_NOTIFY_DEVICE_LOST,             /* renderer reported device removal; the owner must recreate everything */
    NUE_GFX_NOTIFY_DESTROYING,
    NUE_GFX_NOTIFY_DEVICE_RESET             /* (0.1.3) nue_gfx_reset_device ran: a = new generation; recreate every GPU object */
} nue_gfx_notification;
typedef void (NUE_CALL *nue_gfx_listener_fn)(void* userdata, nue_gfx gfx, nue_gfx_notification what, int32_t a, int32_t b);
NUE_API nue_result NUE_CALL nue_gfx_add_listener(nue_gfx gfx, nue_gfx_listener_fn fn, void* userdata);
NUE_API nue_result NUE_CALL nue_gfx_remove_listener(nue_gfx gfx, nue_gfx_listener_fn fn, void* userdata);

/* ============================================================================================== native access (0.1.9)
 * For modules that must record work with the OS graphics API itself (vendor upscalers and frame generators: FSR 3, XeSS, DLSS; later MetalFX). bgfx has no public entry for
 * this: the gfx module provides it with a small patch of bgfx. Everything here is [render] unless it says otherwise and works only on a live MANAGED context of the
 * renderers D3D11, D3D12, Vulkan and Metal; elsewhere (NOOP, OpenGL, PREPARE mode, bgfx not built) it returns NUE_ERR_UNSUPPORTED. */

/* The native object behind a bgfx texture (texture id = bgfx::TextureHandle::idx), valid inside a native pass of the same frame. Callable on the render thread and from inside
 * a native pass (bgfx's own render thread, which is not the thread that created the context); `state` is only filled inside a pass, 0 outside. */
typedef struct nue_gfx_native_texture {
    uint32_t struct_size;
    nue_renderer renderer;
    uint64_t resource;          /* ID3D11Resource*, ID3D12Resource*, VkImage, id<MTLTexture> */
    uint32_t native_format;     /* DXGI_FORMAT, VkFormat, MTLPixelFormat */
    uint32_t state;             /* D3D12_RESOURCE_STATES / VkImageLayout the resource is in when the pass runs; the pass must leave it in that state */
    int32_t width, height;
    uint32_t reserved[4];
} nue_gfx_native_texture;
NUE_API nue_result NUE_CALL nue_gfx_get_native_texture(nue_gfx gfx, uint32_t bgfx_texture, nue_gfx_native_texture* out);

/* What a native pass records into. */
typedef struct nue_gfx_native_pass {
    uint32_t struct_size;
    nue_renderer renderer;
    uint64_t device;            /* ID3D11Device*, ID3D12Device*, VkDevice, id<MTLDevice> */
    uint64_t command_list;      /* ID3D11DeviceContext*, ID3D12GraphicsCommandList*, VkCommandBuffer, id<MTLCommandBuffer> */
    uint64_t queue;             /* ID3D12CommandQueue*, VkQueue, id<MTLCommandQueue>; 0 on D3D11 */
    uint64_t vk_instance, vk_physical_device;   /* Vulkan only */
    uint32_t frame_index;
    uint32_t reserved[5];       /* reserved[0] = the Vulkan queue family index of `queue` (documented use; a named field would change the layout, so it stays here until a major change) */
} nue_gfx_native_pass;
typedef void (NUE_CALL *nue_gfx_native_pass_fn)(void* userdata, nue_gfx gfx, const nue_gfx_native_pass* pass);
/* One-shot for the frame being built: bgfx's render thread calls `fn` while it records the frame, after the commands of view `after_view` and before the next view. The
 * pass restores the pipeline state it changed (D3D11) and leaves every resource in the state it found. */
NUE_API nue_result NUE_CALL nue_gfx_schedule_native_pass(nue_gfx gfx, uint16_t after_view, nue_gfx_native_pass_fn fn, void* userdata);

/* Before the device exists (SDKs that must initialise first or need extra extensions). Both are process-wide, [any], and only affect contexts created afterwards:
 *   nue_gfx_add_pre_device_hook: `fn` runs inside nue_gfx_create (MANAGED), on the render thread, right before the renderer's device / instance is created, with the
 *     renderer that was chosen (e.g. Streamline's slInit for DLSS).
 *   nue_gfx_add_vulkan_extension: the Vulkan instance (device_level = 0) or device (device_level = 1) extension the SDKs of FSR 3 / XeSS / DLSS ask for; requested in
 *     addition to bgfx's own. An unsupported extension is skipped and logged, never fatal. */
typedef void (NUE_CALL *nue_gfx_pre_device_fn)(void* userdata, nue_renderer renderer);
NUE_API nue_result NUE_CALL nue_gfx_add_pre_device_hook(nue_gfx_pre_device_fn fn, void* userdata);
NUE_API nue_result NUE_CALL nue_gfx_remove_pre_device_hook(nue_gfx_pre_device_fn fn, void* userdata);
NUE_API nue_result NUE_CALL nue_gfx_add_vulkan_extension(const char* name, nue_bool device_level);

#ifdef __cplusplus
} /* extern "C" */
#endif
#endif /* NUE_GFX_H */
