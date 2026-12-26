# nue_gfx - the graphics context (`include/nue/gfx.h`)

Owner: the gfx session. Files: `include/nue/gfx.h`, `src/core/gfx.cpp` (always compiled: registry, state machine, listeners, renderer choice, budget),
`src/gfx/` (bgfx half, compiled with `-DNUE_WITH_GFX=ON`), `cmake/NueGfx.cmake`, `samples/hello_gfx`, `tests/gfx`. Third-party code: `THIRD_PARTY_GFX.md`.
The Direct3D 9 layer is a client of this module: `GFX_D3D9_SEAM.md` and `REQUESTS_gfx.md`.

## 1. What it does

`nue_gfx` connects a window to bgfx. One context = one window + one bgfx instance (bgfx is a process-wide singleton; a second MANAGED context gets
`NUE_ERR_BUSY`, except NOOP ones, which then are bookkeeping only).

| Mode | Flag | Who calls `bgfx::init` | State |
|---|---|---|---|
| **MANAGED** (default) | - | `nue_gfx_create` | implemented; **needs `-DNUE_WITH_GFX=ON`**, otherwise `NUE_ERR_UNSUPPORTED` (NOOP renderer still works as bookkeeping) |
| **PREPARE** | `NUE_GFX_PREPARE_ONLY` | the client, with the values of `nue_gfx_get_native` (`platform_nwh`, `platform_ndt`, `renderer`, pixel size) | implemented, always available; the path the D3D9 layer uses today |
| NOOP renderer | `NUE_RENDERER_NOOP` | with the module: bgfx's own Noop renderer (all API calls are legal, nothing is drawn); without it: bookkeeping | for tests, servers, CI |

### Build

```
git submodule update --init --depth 1 third_party/SDL third_party/nue_bgfx
cmake --preset windows-x64 -DNUE_WITH_GFX=ON            # also linux-x64, android-arm64, ios-arm64, windows-x86
```

`NUE_WITH_GFX` is **OFF by default** (bgfx adds ~2 minutes to a clean build and a submodule download of ~150 MB). Handle limits are bgfx compile-time constants
(`NUE_GFX_MAX_TEXTURES` etc., default 16384 textures/buffers, 1024 frame buffers, because the D3D9 layer needs them; `nue_gfx_desc.max_*_handles` only warn when
asking for more). With the module on, `nue_build_info.has_gfx` is true, bgfx/bx/bimg are folded into `libnue` and a **static SDK installs them next to it**
(targets `nue::bgfx`, `nue::bx`, `nue::bimg` in the `nue` export set, `nue_HAS_GFX` in `nueConfig.cmake`; bgfx.cmake's own install is off because it would also install bimg_decode/encode); a shared SDK needs nothing else.

## 2. Threads

The **render thread** is the thread that called `bgfx::init`: in MANAGED mode the thread that calls `nue_gfx_create`; in PREPARE mode the thread where the client
initialised bgfx (`nue_gfx_notify_initialized(true)` records it). `[render]` calls (`create`, `destroy`, `present`, `apply_pending`, `reset_device`, `request_capture`)
must be made there (`NUE_ERR_WRONG_THREAD` otherwise). Everything else is `[any]`: `resize`, `suspend`, `resume`, `set_vsync`, `handle_event`, `report_device_lost` only
record the change under a mutex and notify listeners synchronously on the calling thread; the render thread applies the change (`bgfx::reset`) in its next
`present` / `apply_pending`, or immediately when the caller already is the render thread. A client with a worker thread that owns bgfx (the D3D9 dll with
`worker_thread=1`) creates the context on that worker.

## 3. Renderer choice

Order of precedence: `nue_gfx_desc.renderer` (strict: no fallback) > config key `gfx.renderer` (comma list, first that initialises wins; names: `d3d11 d3d12 vulkan
metal opengl gles noop auto`, aliases `dx11 vk gl`) > platform order, filtered by what bgfx has compiled in:

| Platform | Order |
|---|---|
| Windows | Direct3D 11, Vulkan, Direct3D 12, OpenGL |
| Linux | Vulkan, OpenGL, OpenGL ES |
| Android | Vulkan, OpenGL ES |
| iOS | Metal |

`bgfx::Init::fallback` is off: the engine owns the fallback loop, and a failed candidate is logged with the reason. Flag overrides from config:
`gfx.vsync gfx.debug gfx.hdr10 gfx.srgb gfx.single_threaded gfx.max_anisotropy gfx.capture` (bool), `gfx.msaa` (int), `gfx.shader_cache` (VFS path).
Flags: `VSYNC`, `DEBUG` (debug runtime / validation layers), `HDR10` and `SRGB_BACKBUFFER` (swap chain flags), `MAXANISOTROPY`, `SINGLE_THREADED` (calls
`bgfx::renderFrame()` before init: no bgfx render thread; the context thread must stay the same), `CAPTURE` (frame read-back, section 8). GPU preference on hybrid machines:
set `nue_power_request.gpu` before `nue_gfx_create`; with two or more adapters the context picks the first discrete (HIGH_PERFORMANCE) or integrated
(LOW_POWER) one by PCI vendor/device id (`bgfx::Init.vendorId/deviceId`).

## 4. Native handles

`nue_gfx_get_native` returns `platform_nwh` / `platform_ndt`, already in bgfx terms. Source: the `nue_window` (SDL3 window properties through the backend) or an
**adopted** native window (`nue_gfx_desc.native_window`, plus width/height): never destroyed, never moved.

| Native kind | `nwh` | `ndt` | Note |
|---|---|---|---|
| `WIN32_HWND` | HWND | 0 | verified (D3D11, hidden window) |
| `X11_WINDOW` | X11 `Window` id | `Display*` | written, not run |
| `WAYLAND_SURFACE` | `wl_surface*` | `wl_display*` | bgfx gets `platformData.type = Wayland` and makes its own `wl_egl_window`; written, not run |
| `ANDROID_WINDOW` | `ANativeWindow*` | 0 | written, not run |
| `UIKIT_WINDOW` / `COCOA_WINDOW` | `extra` (the `CAMetalLayer*`) when the backend fills it, else the window | 0 | the SDL3 backend does not fill `extra` yet: `REQUESTS_gfx.md` |

The null backend invents handles for tests; a real renderer is refused on them (`NUE_ERR_UNSUPPORTED`, "headless").

## 5. Lifecycle, device lost, reset (what `TestCooperativeLevel`/`Reset` need)

`nue_gfx_get_state`: `OK`, `SUSPENDED` (surface gone or app in background), `DEVICE_LOST` (lost while suspended), `NEEDS_RESET`, `ORPHANED` (window destroyed).

| D3D9 | gfx |
|---|---|
| `TestCooperativeLevel` | OK -> `D3D_OK`; SUSPENDED / DEVICE_LOST -> `D3DERR_DEVICELOST`; NEEDS_RESET -> `D3DERR_DEVICENOTRESET` |
| `Reset` after NOTRESET | recreate the layer's GPU objects, `nue_gfx_reset_device` (MANAGED: `bgfx::shutdown` + `init` again, `generation`++, `NUE_GFX_NOTIFY_DEVICE_RESET`; PREPARE: only clears the state and notifies) |
| `Reset` as resize of the game's back buffer | **not** a gfx call: the game's back buffer is the layer's offscreen target; `nue_gfx_resize` is the *window's* swap chain |

Sources of events: `nue_gfx_set_auto_events(true)` or `nue_gfx_handle_event` (`PIXEL_SIZE_CHANGED` -> resize while following the window; `SURFACE_LOST`, `APP_PAUSED` ->
suspend; `SURFACE_CREATED`, `APP_RESUMED` -> resume). MANAGED `present` while suspended returns `NUE_OK_NOOP`, while NEEDS_RESET `NUE_ERR_DEVICE_LOST`. Device loss in MANAGED mode comes from
bgfx's `fatal(DeviceLost)` callback (D3D11/D3D12 device removed) and is reported to listeners (`NUE_GFX_NOTIFY_DEVICE_LOST`); a PREPARE client that sees its own bgfx fatal calls
`nue_gfx_report_device_lost`. **Surface re-creation** (Android `SURFACE_CREATED` with a new `ANativeWindow`, iOS layer change): bgfx cannot re-point its main swap chain, so on
resume with a different native handle the device is rebuilt (generation++, `DEVICE_RESET`); same handle (desktop): plain `bgfx::reset`. While suspended nothing is submitted.

## 6. Capabilities

* `nue_gpu_probe` (no device): the platform layer's probe (DXGI, Vulkan, EGL, Metal: `nue_platform_ops.gpu_probe`; all four platform layers have one) or a conservative table.
* `nue_gfx_get_gpu_caps`: that probe **merged with the live renderer**: per `nue_format_family` the bgfx format caps of every format of the family (sample, filter, mipmaps,
  render target, blend, sRGB, storage, MSAA, `NUE_FMTSUP_EMULATED` = bgfx's `2D_EMULATED`), max sizes, layers, render targets, compute; anisotropy, 3D size, MSAA count and memory stay
  the probe's (bgfx does not expose them). `D32F_STENCIL8` is reported unsupported (bgfx has no such format). NOOP contexts return the probe only (bgfx's Noop caps are not real).
* `nue_gfx_get_caps`: renderer name, adapter name (matched by PCI id in `nue_system_info.gpus`), vendor/device, handle limits.
* `nue_gfx_get_tex_caps`: `nue_tex_caps` for `nue_texture` from the exact bgfx format flags (`nue_tex_caps_from_bgfx`); before bgfx exists from the probe.
* bimg is built **without its ASTC decoder** (see `THIRD_PARTY_GFX.md`): a driver without ASTC (every desktop GPU) reports ASTC as unsupported, not emulated; the texture module transcodes.

## 7. Memory, cache, log

* GPU allocations are accounted in the engine's **`texture` budget** (memory.h): `nue_gfx_memory_request(bytes)` before creating a big resource (`NUE_ERR_OVERFLOW` = does
  not fit even after eviction), `nue_gfx_memory_report(-bytes)` when it is destroyed, `nue_gfx_add_evictor` for the hook (called on `request` that does not fit and on
  `NUE_EVENT_MEMORY_PRESSURE` through the budget, with the pressure level). The limit is `nue_memory_info` policy (fraction of GPU/process memory), overridable with `budget.texture.*`.
  If the texture module registered the budget first (`nue_tex_budget_attach_engine`) its own eviction hook stays and gfx evictors are not called by it; register the client's
  hook with the texture budget in that case (open point, see 10).
* `shader_cache_dir` (VFS path, `gfx.shader_cache` overrides) is resolved and created at `nue_gfx_create`; bgfx's callback `cacheRead/Write` (pipeline caches, driver binaries)
  stores `bgfx_<id>.bin` files there (atomic rename). `nue_gfx_get_shader_cache_dir` gives the native path to clients with their own caches (the D3D9 layer's `.nsc` files).
* bgfx's trace and fatal messages go to the engine log under the tag `bgfx` (errors as warnings, the rest as debug). Fatal errors other than device lost are logged and do **not**
  abort the process (bgfx's own default does).
* **Frame timing log**: config `gfx.stats_interval = N` (frames; default 0 = off) makes the bgfx backend log one line every N frames under the tag `gfx`: average and worst GPU time of the frame (bgfx timestamp queries; 0 samples when the driver has none), bgfx render thread CPU time, time between two `bgfx::frame` calls, how long `frame()` waited for the render thread and the render thread for the API thread, draws per frame. Reads `bgfx::getStats` only (no per-view profiler, which would end render passes per view). The figures lag the frame being submitted by a frame or two. Only for contexts that submit through `nue_gfx_present`. On Vulkan a second line gives the render pass structure (from counters in the bgfx patch, `bgfx::nue::getPassStats`): passes begun per frame, how many re-open the same framebuffer as the pass before (view rectangle change, blit, compute), colour attachments loaded from memory vs cleared, depth loaded, depth-stencil buffers whose depth is cleared while their stencil is loaded (a clear of the depth alone on a D24S8 buffer: the buffer is read all the same; clear both when nothing uses the stencil), depth written back (a view whose clear flags carry `BGFX_CLEAR_DISCARD_DEPTH` is not), and megapixels of attachments per frame: what a tile-based GPU (Mali, Adreno) pays for each pass. A third line counts the swap chains created in the interval (anything above 0 in a steady state is a swap chain being made again every so often: an unhandled suboptimal answer, a size that keeps changing). It also gives the current swap chain's size, image count, present mode and pre-rotation. A fourth counts the Vulkan images created in the interval (textures and render targets, with how many are render targets and their megapixels): an image created on the render thread while playing is a hitch, and the split says whether it is textures being streamed in or targets being made again.
* **Anisotropy limit** (Direct3D 11, 12, Vulkan): `NUE_GFX_MAXANISOTROPY` gives every sampler that asks for anisotropic filtering the device's limit (16). Config `gfx.anisotropy_limit = N` caps it at N; read when the device is made. `gfx.vk_max_anisotropy`, its older name, still works for Vulkan alone. Test: `nue_gfx_gpu_anisotropy` (the mip that is read says the anisotropy in effect: exact on the three). It changes the picture (textures at grazing angles are less sharp), so it is off unless set; samplers that do not ask for anisotropy are never affected.
* **Window without a depth-stencil buffer**: config `gfx.backbuffer_depth = 0`, read when the device is made. An app that draws its scene into targets of its own and only copies the result to the window needs none, and bgfx makes one all the same: 4 bytes per pixel, 16 MB at 2496x1664. Off means that nothing drawn on the window is depth tested. Test: `nue_gfx_local_renderers_hidden` runs with and without it.
* **Vulkan application name**: bgfx puts "bgfx" in `VkApplicationInfo::pApplicationName` and `pEngineName`. Config `gfx.vk_application_name` and `gfx.vk_engine_name` replace them (`bgfx::nue::setVulkanApplicationInfo`); unset, nothing changes. Why it exists: on a Mali-G615 phone the vendor's platform service logs `useCompressionVulkan pid=..., applicationName=bgfx, 0` for every Vulkan image created; what decides that value is not documented anywhere found, and the name is the one input visible in the line.
* **Swap chain image usage** (Vulkan): bgfx creates the window's images as colour attachment + transfer source (reading the window back) + transfer destination (resolving a multisampled back buffer with a copy). Config `gfx.vk_swapchain_attachment_only = 1` leaves the colour attachment alone (`bgfx::nue::setVulkanSwapChainAttachmentOnly`); it is ignored with `NUE_GFX_CAPTURE`, and a multisampled back buffer is then resolved by the render pass (same picture). On Android the driver turns that usage into flags for the system's buffer allocator; whether it changes anything there (frame buffer compression of the window's buffers) is for a phone to show. The stats line prints the usage in effect. **Not run with a picture check**: the window cannot be read back in that mode.
* **GPU time per render pass** (Vulkan): config `gfx.pass_times = K` together with `gfx.stats_interval` logs, every interval, the K render passes with the largest average GPU time: position in the frame, first view, average and worst ms, in how many frames it appeared, target (framebuffer handle or the window), size, colour and depth format, draw calls, texture bindings with an anisotropic sampler (bindings a draw shares with the draw before are not counted again, so it is a lower bound: zero means none), what the pass loaded, cleared and wrote back, and when it starts in the frame; before them, the sum of all passes and the span from the begin of the first pass to the end of the last (the difference is blits, compute, native passes and waiting). How: a timestamp query before every render pass begins and after it ends, in a query pool of the patch's own (`bgfx::nue::setPassTimes` / `getPassTimes`); bgfx's per-view timers need its profiler, which ends the render pass at every view and would change what is measured. Reading it on a tile-based GPU: a pass is a fragment job that runs when the GPU gets to it, so a pass's time runs from "everything before it is done" to "it is done"; with the GPU busy that is the cost of the pass, and the sum is close to the frame's GPU time. It is a diagnostic: two timestamps per pass and one copy of the results per frame; leave it off when measuring fps. Up to 96 passes per frame are timed. Run on the dev machine (`nue_gfx_gpu_offscreen`, Vulkan, windowless): one pass comes back with its view, size and flags; **the numbers of a phone were not seen by this session**.

## 8. Frame capture

Flag `NUE_GFX_CAPTURE`, then `nue_gfx_request_capture(fn, ud)` (one shot): `fn` receives the next presented frame as BGRA8, top row first. Used by the local test.

## 9. Sample and tests

| What | Where | Runs |
|---|---|---|
| `nue_sample_hello_gfx` | `samples/hello_gfx` | clear + coloured triangle + textured quad with bgfx's pre-compiled shaders (every renderer, no shader compiler); `--noop --frames N` runs headless |
| `nue_gfx_smoke` (ctest) | the sample with `--noop --frames 30` on the null backend through bgfx's Noop renderer | CI (when `NUE_WITH_GFX=ON`) |
| `nue_gfx_test_lifecycle` (ctest) | `tests/gfx/test_lifecycle.cpp`: names, config overrides, adopted windows and handle mapping, state machine, listeners, cache dir, budget with eviction, NOOP presents | CI, with and without the module |
| `nue_gfx_gpu_offscreen` (ctest) | `tests/gfx/gpu/test_offscreen.cpp`: the real renderers **without a window** (`NUE_GFX_OFFSCREEN`): Direct3D 11, Direct3D 12, Vulkan (a renderer that cannot start is skipped with a message): clear into a texture, blit, `bgfx::read` back, native passes (order, device / queue / command list, native texture and its state), resize, argument rules | CI and by hand (needs the module; skips where there is no GPU) |
| `nue_gfx_gpu_draw_state` (ctest) | `tests/gfx/gpu/test_draw_state.cpp`, windowless as above: what a draw keeps from the draw before (constants not set again, a shared vertex buffer, another program, texture, view, frame) and depth bias values that differ in every frame, same picture on Direct3D 11, Direct3D 12 and Vulkan; on Vulkan also the counters | CI and by hand (needs the module; skips where there is no GPU) |
| `nue_gfx_gpu_draw_state_d3d` (ctest) | `tests/gfx/gpu/test_draw_state_d3d.cpp`, windowless as above, Windows only: the kinds of draw the test above has no shaders for (textures read by the vertex shader, instances, indirect draws, compute work between the draws of a view, a cube read as an array, constants of two uniforms), same picture on Direct3D 11 (twice in one process) and Direct3D 12 | CI and by hand (needs the module; skips where there is no Direct3D) |
| `nue_gfx_gpu_anisotropy` (ctest) | `tests/gfx/gpu/test_anisotropy.cpp`, windowless as above: the limit of anisotropic filtering, read off a texture with a colour per mip | CI and by hand (needs the module; skips where there is no GPU) |
| `nue_gfx_gpu_uploads` (ctest) | `tests/gfx/gpu/test_uploads.cpp`, windowless as above: frames that upload nothing, a little and 48 MB at once, read back | CI and by hand (needs the module; skips where there is no GPU) |
| `nue_gfx_gpu_transient_textures` (ctest) | `tests/gfx/gpu/test_transient_textures.cpp`, windowless as above: bgfx's transient textures, in numbers and orders that make the renderer place them elsewhere from frame to frame, drawn with and read back | CI and by hand (needs the module; skips where there is no GPU) |
| `nue_gfx_gpu_frame_buffer_reuse` (ctest) | `tests/gfx/gpu/test_frame_buffer_reuse.cpp`, windowless as above: a frame buffer made, used and destroyed in every frame while the render thread is held until its handle belongs to another one; the picture must have the size of the first. Direct3D 11, Direct3D 12, Vulkan | CI and by hand (needs the module; skips where there is no GPU) |
| `nue_gfx_local_renderers_hidden` (ctest label `gpu`) | `tests/gfx/local`: real renderers (D3D11 required; Vulkan, D3D12, OpenGL if present) on **hidden** windows (never shown, never fullscreen): caps, clear + draw + pixel read-back, the passes on the window (a present without a clear: one pass, nothing loaded, no depth written back; two passes with another target in between keep the depth between them), resize, suspend/resume, device reset, budget | only with `-DNUE_GFX_LOCAL_TESTS=ON`, by hand on a machine with a GPU |
| `nue_gfx_local_prerotate_hidden` (ctest label `gpu`) | `tests/gfx/local`: Vulkan swap chain pre-rotation, simulated at 0, 90, 180 and 270 degrees on a **hidden** window: the captured image is the logical picture turned (corners, a partial clear, a scissor) | only with `-DNUE_GFX_LOCAL_TESTS=ON`, by hand on a machine with a GPU |

## 10. Offscreen contexts, native access, reserved views (API 0.1.9)

**`NUE_GFX_OFFSCREEN`**: a real renderer (Direct3D 11/12, Vulkan; Metal and OpenGL are initialised the same way but OpenGL on Windows makes a window of its own, so it is not tried by the
tests) with no window and no swap chain: `bgfx::init` gets no native window handle, `width`/`height` come from the descriptor, `nue_gfx_present` submits the frame, `nue_gfx_resize` changes the
size bgfx reports. For GPU tests and tools that draw into textures (`bgfx::readTexture` of a `BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK` texture); nothing is ever shown and there is no sound.

**The bgfx patch.** bgfx has no public API to record into the OS command list, to learn the native object behind a texture or to ask Vulkan for extensions. NUE's own bgfx
(`third_party/nue_bgfx`, `docs/NUE_BGFX.md`) has it, as commits: the files `nue_native.h`, `nue_native_p.h`, `nue_native.cpp`, `nue_draw.h`, `nue_vk_draw.h`, `nue_vk_sets.h`,
`nue_vk_memory.h` and `nue_d3d11_draw.h`, and places marked `NUE-PATCH:<id>` in bgfx's own files. "The patch" and the ids below are those. What it adds:

| Piece | Behaviour |
|---|---|
| `nue_gfx_schedule_native_pass(gfx, after_view, fn, ud)` | one shot for the next `nue_gfx_present`: bgfx's render thread calls `fn` after the commands of `after_view` (in the frame's view order, `setViewOrder` included) and before the first command of a later view; at the end of the frame when no later view has commands. At most 8 per frame, run in view order |
| Direct3D 11 | `command_list` = the immediate `ID3D11DeviceContext*`; afterwards bgfx re-binds render target, viewport, topology, shaders, blend/depth and compute state, so the pass need not restore them |
| Direct3D 12 | `command_list` = the open `ID3D12GraphicsCommandList*`, `queue` = the `ID3D12CommandQueue*`; bgfx has flushed its batch and kicked the list before the pass and sets its root signature, descriptor heaps and pipeline state again before its next draw |
| Vulkan | `command_list` = the primary `VkCommandBuffer` with **no render pass open** (bgfx ends it when a pass is due and begins again when it needs one), `queue`, `vk_instance`, `vk_physical_device`, and the queue **family index in `nue_gfx_native_pass.reserved[0]`** |
| `nue_gfx_get_native_texture(gfx, id, &t)` | `resource` (`ID3D11Resource*` / `ID3D12Resource*` / `VkImage`), `native_format`, size, and **`state`** (`D3D12_RESOURCE_STATES` / `VkImageLayout` bgfx tracks) which is only given inside a native pass (0 outside: reading it from the API thread would race the render thread). It fails with `NUE_ERR_BAD_STATE` until bgfx has processed the frame that created the texture. A texture created with `BGFX_TEXTURE_COMPUTE_WRITE` has the UAV flag (D3D12 `ALLOW_UNORDERED_ACCESS`) / `STORAGE` usage (Vulkan); the pass must leave every resource in the state it found |
| `nue_gfx_add_vulkan_extension(name, device_level)` | read by `nue_gfx_create` for Vulkan contexts and added after bgfx's own list; unsupported names are skipped and traced, never fatal. Feature structs (timeline semaphores, buffer device address...) a vendor SDK needs in the `VkDeviceCreateInfo` chain are **not** handled: a provider that needs them reports itself unavailable |
| `nue_gfx_add_pre_device_hook` | run by the core right before the device or instance exists (nothing to do in the bgfx half) |
| Views clipped on the API thread (`view-clip*`, `debug-text-flags*`; every renderer) | a frame buffer destroyed in a frame gives its handle back when `bgfx::frame` returns, before the render thread has started on that frame. bgfx clipped the views to their targets (and picked the palette of the debug text) on the render thread from the API thread's tables, where the handle may be the next frame buffer by then: views clipped to the wrong size, or a crash in `Frame::sort` on a half-written entry. Both are read in `Context::swap` now. Making, using and destroying a frame buffer in every frame, as the upscalers do, is safe |

**When the originals are updated** in nue-bgfx (`third_party/nue_bgfx/nue/docs/UPDATING.md`): run `nue_gfx_gpu_offscreen`, which exercises passes on Direct3D 11, Direct3D 12 and Vulkan, and
re-check that `Frame::m_viewOrder` (valid only for views that have commands) and the view-change blocks of the renderers still look as described here.

Not done: OpenGL, frame generation that replaces the swap chain (FSR 3 FG), a hook before the Vulkan device is created for
features, the callback from the render thread when `NUE_GFX_SINGLE_THREADED` is set differs only in the thread (the callback then runs inside `nue_gfx_present`).

**Vulkan render pass merging (tile-based GPUs).** Two more edits of the patch (`vk-rect-merge-break`, `vk-pass-merge`, `vk-pass-merge-clear`), picture-neutral: (1) a view whose rectangle differs but whose
framebuffer is the same no longer ends the render pass. The pass is begun over the whole target, the view rectangle stays viewport and scissor, and a clear of a part of the target is a load plus a
clear quad (a full-target clear is still a `LOAD_OP_CLEAR`); a different framebuffer, a blit, a compute or native pass, or the profiler still ends the pass. (2) `BGFX_CLEAR_DISCARD_DEPTH` /
`BGFX_CLEAR_DISCARD_STENCIL` in the clear flags of ANY view of the pass (same framebuffer, contiguous, no blit / compute / native pass in between) applies to the whole pass: the depth is not written
back (`STORE_OP_DONT_CARE`). Mark the last view that draws into a depth buffer nobody reads afterwards, never a pass whose depth a later pass of the frame loads. Run: `nue_gfx_gpu_offscreen` draws two
views with different rectangles and partial clears on one target on D3D11, D3D12 and Vulkan: the picture is the same, and on Vulkan the two views are one render pass (`getPassStats`). Not done:
lazily allocated / transient depth (every pass on that depth would have to clear and discard; opt-in per buffer, after the discard marks are measured), `LOAD_OP_DONT_CARE` for the colour of an offscreen target (a pass whose first draw covers the target should clear instead: a clear costs a tile-based GPU nothing, a load is a read of the whole target).

**Vulkan draw cost.** bgfx's Vulkan renderer did the same work for every draw, whatever the draw before had left in place: it copied the whole constant block of both stages to upload memory, hashed the
state, the shaders' attributes and the vertex layout to look the pipeline up, looked the descriptor set up and bound it, and bound the vertex buffers again when only the first vertex differed. With
thousands of draws per frame that is most of the render thread. The edits `uniform-version*`, `vk-draw-*`, `vk-depth-bias-*`, `vk-pipeline-save` and `vk-buffer-update*` (code in `nue_vk_draw.h`)
replace it, picture-neutral and always on:

* every uniform has a version that goes up when it is set; a shader's constant block is written only when one of its uniforms (or a predefined one: matrices, alpha reference) changed since the block
  written last, otherwise the draw binds the bytes that are already there, through its own dynamic offset. The two stages are independent: a new model matrix does not copy the pixel shader's constants.
  A draw that sets no uniform still binds valid constants;
* pipelines and descriptor sets are found in tables by a small key made of what selects them (sets for one frame, pipelines until a program or a vertex layout goes), and nothing is bound that is already bound. A blit, compute dispatch, native pass or
  view change forgets what was bound;
* the first vertex goes into the draw call (`firstVertex`, `vertexOffset`), so meshes that share a vertex buffer do not bind it again. Not for instanced, indirect or multi-stream draws, nor for a
  vertex shader that reads the vertex index (`gl_VertexIndex` would include it: the SPIR-V is searched for it when the shader is created);
* a descriptor set is kept for later frames and found by what is in it (`nue_vk_sets.h`): the bindings of the program, the constant buffers and, per texture, its handle and serial number, sampler, view and
  layout. No set is written twice, so frames in flight do not matter, and a set of a destroyed texture, or of a transient one whose image moved, is never found again. Sets with storage buffers, images or samplers with a palette colour live
  for one frame, as in bgfx; above 16384 sets all are made again. `draw_bench` (3400 draws, 725 programs, AMD iGPU): render thread -11 %, whole process -9 % of the cycles;
* the tables remember which entry was asked for after each one: frames are alike, so it is looked at first and fetched from memory beforehand (render thread -4 %; doing the same with the draws themselves gained nothing);
* the image view cache holds 8192 views, was 1024: a scene with more textures than that destroyed and created views in every frame. The last view of each texture and the common samplers are found without a hash;
* the depth bias is dynamic state (`vkCmdSetDepthBias`; edits `vk-depth-bias-*`), only whether there is one belongs to the pipeline. bgfx compiled the values in, so a game that computes the bias per
  object made a pipeline for every value: a file read, a pipeline cache object and a compile, 1.5 to 3 ms on the render thread each, about one per frame. In the first 464 frames of the
  race measured below: 380 pipelines before, 48 with it, made in 200 and 23 of the frames (the fps of this step were not measured: other programs kept the machine busy);
* a pipeline that came from the application's cache is written back only when the driver changed its data, and the cache file is opened once, not twice (`gfx_bgfx.cpp`);
* copies into buffers need a barrier between them only when they write the same bytes.

`gfx.stats_interval` logs a line "draw work per frame (Vulkan)" with what was written, reused, made and bound (`bgfx::nue::getDrawStats`). Test: `nue_gfx_gpu_draw_state` (pictures on Direct3D 11, 12 and Vulkan, counters on
Vulkan). Measured with a recompiled Xbox 360 game (about 5,000 draws and 150 render passes per frame, AMD Ryzen 7 iGPU, laptop charging; before and after run in
turns, two rounds, 14 s of a race each): 42.0 and 35.4 fps before, 51.7 and 44.8 after; median render thread 18.4 and 20.8 ms before, 11.7 and 12.0 after (Direct3D 11 in the same rounds: 52.0 and 48.9 fps, 16.6
and 17.7 ms). What limits the frame there now is the GPU (17 to 19 ms in those rounds), whose time for the same work reached 29 ms in other runs, as the laptop's clocks go. Tried and left out: narrower external
dependencies of the render passes and sampling barriers for the fragment stage only, switched on and off every 64 frames of one run: no difference beyond the noise (at most 0.4 ms). Not measured on a phone, where
the cost of a pass is another. The validation layer with synchronisation validation (Android emulator's copy) has nothing to say about `nue_gfx_gpu_*` and `draw_bench`.

**Direct3D 11 draw cost.** The same idea for Direct3D 11 (edits `d3d11-draw-*`, code in `third_party/nue_bgfx/bgfx/src/nue_d3d11_draw.h`), picture-neutral and always on:

* constants are written per stage and only when a uniform behind them changed, into one 512 KB dynamic buffer (`WRITE_NO_OVERWRITE`; when it is full the
  driver renews it), and bound with an offset (`VSSetConstantBuffers1`). bgfx built both blocks and sent both with `UpdateSubresource` for every draw that set any uniform. Needs Direct3D 11.1 (Windows 8 and later,
  options `ConstantBufferOffsetting` and `MapNoOverwriteOnDynamicConstantBuffer`); without it bgfx's own way is used;
* one `Map` writes the constants of up to 64 draws: at the first draw whose constants are not known, the renderer walks ahead in the sorted order, applies the uniforms of the draws that follow and writes their
  constants. It stops at another view, compute work, a draw that may be left out (occlusion query, empty scissor) and a shader whose constants are more than a copy of one uniform (its own `Map`, as before).
  With `bgfx::setMarker` in a build that has annotations it goes one draw at a time, so that the names stay with their draws;
* textures and samplers: only the slots that differ are set, for the vertex stage only when the vertex shader declares a resource (read from its byte code), and unordered access views only when there are or were some. bgfx
  set all 16 slots of everything after every change of program, five calls. A change of program looks a texture up again only when the new program wants another kind of view of it;
* shaders, vertex buffers, input layout, scissor and rasterizer state are set only when they differ; the first vertex goes into the draw call as on Vulkan (`SV_VertexID` never includes it on Direct3D);
* common samplers and input layouts are found without hashing what they are made from.

A view change, a compute dispatch and a native pass forget what was bound. Test: `nue_gfx_gpu_draw_state_d3d`. Measured with `draw_bench` (AMD Ryzen 7 iGPU): render thread -40 % (8.9 -> 5.3 ms), cycles of the whole
process -36 %, memory the same; then one `Map` for many draws: render thread -29 to -31 %, whole process -14 %. What is left is the runtime's and the driver's.

**Measuring the cost of a draw.** `tests/gfx/bench` is a project of its own that builds nothing but the patched bgfx: `scene.dll` draws a frame with the shape of a recompiled Xbox 360 game in a race (3400 draws in 59
views on 10 targets, 44 of them full screen copies, 725 programs, constants, vertices and indices that change in every draw) and `draw_bench <d3d11|d3d12|vulkan> <old.dll> <new.dll>` runs several builds of it
**in turns in one process**, 60 frames each, and prints medians and the paired difference: the render thread's time and processor cycles, the whole process's cycles (the driver's threads are in them), the
encoder, the memory each build took and a hash of its picture. Two runs cannot be compared on a laptop, whose processor and GPU share one power budget; two builds in turns can: the same build twice
differs by up to 2 %, 4 % while other programs compile. How to build it is at the top of its `CMakeLists.txt`.

The figures above are of bgfx's API 166. On API 178 (nue-bgfx, 4e25ce6 against the draw cost commits on top of it; same machine and benchmark, both orders): Direct3D 11 render thread -58 % (4.5 -> 1.9 ms),
whole process -46 %; Vulkan render thread -25 % (5.8 -> 4.4 ms), whole process -19 %, memory 300 -> 209 MB; Direct3D 12, where nothing changed, the same within 2 %. The pictures are identical. Not measured in a
game or on a phone.

**Memory of the Vulkan renderer.** Edits `vk-memory-*`, sizes in `third_party/nue_bgfx/bgfx/src/nue_vk_memory.h`. bgfx took memory for the worst case when the device was made; now it follows what is used:

* uploads (vertices, indices, textures) of each frame in flight went through 32 MB, three times: now 4 MB, that grow to the next power of two (32 MB at most) after a frame that needed more and shrink after 128
  frames that did not. What does not fit in the frame that grows gets a buffer of its own, as before;
* the ring of constants begins with a 2 MB block per frame in flight and one more, not two per frame; it grows as before;
* memory of destroyed resources was kept for later ones up to 128 MB for ever: it is still kept, but above 16 MB one allocation per frame goes back to the system;
* descriptor pools of a frame hold 128 sets, were 1024: only compute work and sets with buffers use them now.

`draw_bench`, which writes 6 MB of constants per frame: 247 MB before, 154 after, same speed and picture. Test: `nue_gfx_gpu_uploads`.

**The window's own passes (Vulkan).** Edits `vk-swapchain-seen`, `vk-load-dontcare-color`, `vk-load-dontcare-depth` and the swap chain part of `vk-pass-merge`. A swap chain image comes back from
the present in an undefined layout (bgfx transitions it from `VK_IMAGE_LAYOUT_UNDEFINED` on every acquire), so it holds no picture, and nothing can read the depth-stencil buffer the swap chain owns
once the frame's last pass on the window is over. bgfx nevertheless loaded both in a pass that does not clear (a present that draws the picture over the whole window, as the Direct3D 9 layer and
the upscalers do) and wrote the depth back in every pass: on a tile-based GPU three or four reads and writes of the window's pixels per frame for nothing. Now the FIRST pass of a frame on a swap chain
loads nothing it does not clear (`LOAD_OP_DONT_CARE` for colour, depth and stencil) and the LAST one does not write depth or stencil back (`STORE_OP_DONT_CARE`). Between two passes on the window in
one frame (another target, a blit or a native pass in between) the depth is kept as before. What changes for an app: the window's depth and stencil do not survive from one frame to the next, as its
colour never did; a frame that depth-tests on the window clears the depth first. A depth texture shared with the swap chain (`SwapChain::depth`) is left alone. Run on the dev machine
(`nue_gfx_local_renderers_hidden`, Vulkan, hidden window): the picture checks pass on every renderer, a present without a clear is 1 pass with 0 colour loads, 0 depth loads and 0 depth write-backs, and
two passes on the window with a target in between keep the depth (1 write-back, 1 load). **Not measured on a phone** (the gain is bandwidth a desktop GPU does not pay); Metal and OpenGL ES are untouched.

**Android: the window goes away (Vulkan).** Edits `vk-android-window*` and `vk-suspended-swapchain` of the patch. bgfx keeps the `ANativeWindow` as a bare pointer and creates the Vulkan surface
again on it whenever a surface was lost or a swap chain has to be made again. When the app leaves the foreground Android destroys the window; the last reference to it is then the one inside the
`VkSurfaceKHR`, which bgfx releases right before it creates the new surface, so the loader takes a reference on an object that no longer exists. Seen on a phone as a SIGSEGV when the app goes to
the background: `android::RefBase::incStrong` (fault address 4: the reference block of a destroyed object) under `vkCreateAndroidSurfaceKHR`, on the thread that runs the renderer. Two changes:
(1) a swap chain holds its own reference on its window (`ANativeWindow_acquire` / `_release`) for as long as it points to it, so the pointer is never dangling and a surface on a window that
Android abandoned fails with an error bgfx already handles ("Surface lost"); (2) a suspended renderer (`BGFX_RESET_SUSPEND`, what `nue_gfx_suspend` sets) returns before it looks at the swap
chain: nothing is released or created while the app is away, and a size change, a lost surface or a swap chain to make again are still pending when it resumes (on every platform; run on the
dev machine: `nue_gfx_local_renderers_hidden` resizes the window while suspended and gets the new size after the resume). **The Android part is compiled by CI only** (`android-arm64-gfx`; it is
inside `#if BX_PLATFORM_ANDROID`) and was not run by this session: the cause is read from the crash record and bgfx's code, the phone has to confirm that the crash is gone.

**Vulkan swap chain pre-rotation (off by default; config `gfx.vk_prerotate = 1`).** A phone's panel is a portrait one. A landscape game that creates its swap chain with the identity transform (bgfx's
way) hands the system's compositor a picture it must rotate on every frame; where the display hardware cannot do that, the compositor rotates it on the GPU, which the game then shares, and the driver
answers `VK_SUBOPTIMAL_KHR` to every frame. With the switch on (edits `vk-prerotate-*` of the patch, `bgfx::nue::setVulkanPrerotate`), a swap chain whose surface reports a rotation
(`currentTransform` 90 / 180 / 270) is created in the panel's own orientation with that transform as `preTransform`, and the renderer rotates what is drawn on it, at no cost per frame:

* view rectangles, scissors and clear rectangles of views on the swap chain are mapped into the image;
* every vertex shader gets, when it is created, three more shader modules that turn `gl_Position` before the entry point returns (90, 180, 270; a small rewrite of the SPIR-V, whatever produced it:
  bgfx's shaderc, the Direct3D 9 layer's translator), and the pipelines made for the swap chain use the one of its rotation. A shader whose position output is not found draws unrotated and is traced;
* the app notices nothing: it keeps drawing in the logical size (the window's, `nue_gfx_get_native`), offscreen targets are untouched;
* when the phone is turned over (90 <-> 270) the driver reports suboptimal once and the swap chain is created again with the new transform.

Not rotated, by design: `gl_FragCoord` / `SV_Position` and explicit `dFdx` / `dFdy` in a FRAGMENT shader that draws directly on the window (they are the panel's: pass the position as a varying instead; texture filtering is unaffected), captures of the window
(`nue_gfx_request_capture` returns the panel's image, turned), and `bgfx::blit` to or from the back buffer. Costs: three more shader modules per vertex shader (only with the switch on), one pipeline
per rotation actually used.

The rotation of the position and the rectangle formulas are the ones of Android's guide (https://developer.android.com/games/optimize/vulkan-prerotation: a rotation about Z by the surface's angle applied after the projection, the image at the identity size), which also reports what the compositor's rotation cost on the phone they measured (1 to 3 ms hits to frame times).

Verified on the dev machine with a **simulation**, because a desktop surface is never rotated: config `gfx.vk_prerotate_simulate = 90 | 180 | 270` makes the renderer do all of the above while the swap
chain keeps the identity transform (the backend then gives bgfx the window's size turned, as a rotated surface would), so a capture of the hidden window must show the logical picture turned clockwise by
that angle. `nue_gfx_local_prerotate_hidden` checks the four corners, a strip cleared by a view with its own rectangle and a quad cut by a scissor, for 0, 90, 180 and 270 degrees. **Not verified: a
real rotated surface** (that the driver takes the transform, that the direction of 90 vs 270 matches the panel, and that the compositor stops rotating): only a phone shows that, and whether it buys GPU
time depends on whether that phone's compositor was rotating on the GPU (`dumpsys SurfaceFlinger`: CLIENT composition of the game's layer) or in the display hardware (DEVICE: nothing to gain).

**Views reserved by the engine.** bgfx has 256 views and the draw order is the view id order. Applications and the Direct3D 9 layer (`next_view_++`) use ids **below 240**. Reserved:

| Views | Owner |
|---|---|
| 240..247 | `nue upscale compute`: compute passes of the upscaling module (FSR 2 on bgfx compute, about 8 passes, one view each) |
| 248, 249 | `nue upscale`: the spatial upscalers (FSR 1 uses both); the vendor native passes are scheduled after 249 |
| 250..255 | free: a user interface at native resolution drawn after the upscale needs an id above the upscaler's |

## 11. Status (honest)

| Piece | State |
|---|---|
| MANAGED mode on Windows x64: **Direct3D 11, Vulkan, Direct3D 12 and OpenGL 4.3** | implemented and **run** on the dev machine (AMD Radeon Graphics, hidden windows): caps, clear + draw, pixel read-back, resize (through a window resize event), suspend/resume, device reset, budget (`nue_gfx_local_renderers_hidden`, 177 checks); `hello_gfx --hidden` runs 20+ frames on each |
| Windows x86 (clang i686, static CRT) | built; all 34 ctest entries pass, including the hidden-window test on Direct3D 11, Vulkan, Direct3D 12 and OpenGL (177 checks); needs `-msse4.2` and two bgfx workarounds, in `cmake/NueGfx.cmake` and `src/gfx/x86` |
| Notes from the multi-renderer run | Vulkan swap chains are bound to the window surface: the back buffer can only follow the window (an explicit `nue_gfx_resize` to another size is for D3D/GL). A capture requested in the first frames after a reset/resize of a **Direct3D 12** device returned black; after a few settle frames it is correct (bgfx D3D12 is several frames deep) |
| Android arm64 (Vulkan/GLES, surface lifecycle) | **compiled** here (`android-arm64` preset, NDK 28.2: `libnue.a` with bgfx, no warnings in gfx files); **never run**. CI builds Android and iOS but **runs nothing there** |
| Linux (X11/Wayland, Vulkan/GL/GLES), iOS (Metal) | **written, not compiled or run here** (no Linux/GCC or Xcode on this machine); GCC is stricter: the gfx files were reviewed by hand for it, not compiled with it |
| Surface re-creation / device rebuild on resume | written, not run on any device |
| Device lost on real hardware | the path is covered by `report_device_lost` + `reset_device` in tests; a real TDR was not provoked |
| eviction hook ordering with the texture module's own budget hook | open point (first registrant owns the engine hook) |
| Fatal errors other than device lost keep running | by design, documented |
| Metal native access (macOS, iOS) | with NUE's bgfx at API 178: **not compiled yet** (the first run of the job `ios-arm64-gfx` with it will tell). Before, at API 166: **compiled by CI** (job `ios-arm64-gfx`, run 49500681855, success; it builds with Xcode on a macOS runner) but **never run** (no Mac here, nothing runs in CI): `renderer_mtl.cpp` edits in the patch (`mtl-*` ids): the pass runs after every encoder of the earlier views has ended (no encoder open: MetalFX encodes into the command buffer itself, `command_list` = the current `MTL::CommandBuffer*`, `device` = `MTL::Device*`, `queue` = `MTL::CommandQueue*`), the native texture is the `MTL::Texture*` with `native_format` = `MTLPixelFormat` and, for Metal only, **`state` = the `MTLTextureUsage` bits** (ShaderWrite, RenderTarget...; valid outside a pass too); storage mode is not reported. The anchors were also verified by applying the script on Windows; no device or simulator ran it |
| `NUE_GFX_OFFSCREEN` (Direct3D 11, 12, Vulkan) | implemented and **run** without any window on the dev machine (AMD Radeon Graphics): context, read-back of a cleared texture, resize bookkeeping, 81 checks (`nue_gfx_gpu_offscreen`); OpenGL not tried (it needs a window of its own on Windows) |
| Native passes, native textures, extra Vulkan extensions (bgfx patch) | implemented and **run** on Direct3D 11, Direct3D 12 and Vulkan (x64, offscreen): passes arrive in view order (also for views without commands and at the end of the frame), one shot, with device / command list / queue (Vulkan: also instance and physical device), the native texture and its real state inside the pass (D3D12 `0x4` render target, Vulkan `0x2` colour attachment). **Not run**: an actual vendor SDK recording into the list (none is in the repo), whether the extra Vulkan extensions end up enabled (the test adds a real name and a missing one and the context still starts; bgfx's trace is off in Release, so the enabled list was not read), Metal (written, see its row below), 32-bit (not compiled), Linux, Android and iOS (CI compiles Android and iOS only) |
