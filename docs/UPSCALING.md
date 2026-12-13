# Upscaling and frame generation (`include/nue/upscale.h`, API 0.1.6)

Status: **the API and the provider registry exist and are tested with a fake provider; no real upscaler is implemented yet.** `nue_upscale_list` reports what is
registered and what is available on this machine; today that is only `NONE` (plain scale). The real providers are written by the gfx session (built-in shaders) and
by optional plugin modules (vendor SDKs). This page says what is possible, what each kind needs and what is not decided. Nothing here was run on a GPU.

## 1. What the API gives an application

* One call to **list** the upscalers the machine can use (`nue_upscale_list`), each with a name, a version string, capability flags, the renderers it works on and, when it is not
  available, the reason (no RTX GPU, no motion vectors from the engine, SDK module missing...).
* One **handle** per use (`nue_upscale_create` with a quality mode, an output size, `provides` = the inputs the application can supply, and optional frame generation; AUTO picks
  the strongest provider the application can feed, falling back to NONE) that answers the questions an application cannot get wrong:
  at what **render size** must I draw (`nue_upscale_get_render_size`), what **jitter** must I add to the projection this frame (`nue_upscale_get_jitter`, Halton, the phase count of
  the chosen ratio) and then `nue_upscale_dispatch` with the inputs the provider asked for (colour; depth, motion vectors, exposure, reactive mask for temporal ones).
* **Frame generation** as a mode of the same handle (`OFF`, `X2`, `X3`, `X4`), reported by `nue_upscale_get_info` (`max_framegen`) and `nue_upscale_get_stats`.
* **Quality modes** shared by every provider: native AA (1.0x), ultra quality (1.3x), quality (1.5x), balanced (1.7x), performance (2.0x), ultra performance (3.0x), custom.
  These are the factors of the FSR 2/3, DLSS and XeSS tables; a provider may refine one (documented in its info).

The provider list (names are the public ones; the version string says which release is linked):

| id | kind | needs from the application | frame generation | notes |
|---|---|---|---|---|
| `NONE` | plain stretch | colour | no | always available |
| `BILINEAR`, `BICUBIC`, `LANCZOS` | spatial | colour | no | built-in shaders (gfx session) |
| `CAS` | sharpen only | colour | no | AMD FidelityFX CAS, MIT |
| `FSR1` | spatial (EASU + RCAS) | colour | no | FidelityFX, MIT; works on any frame |
| `NIS` | spatial | colour | no | NVIDIA Image Scaling, MIT |
| `FSR2`, `FSR3` | temporal | colour, depth, motion vectors, jitter, exposure | FSR3: x2 | FidelityFX SDK; D3D12 / Vulkan (and D3D11 through the SDK's own backends) |
| `FSR4` | temporal, ML | as FSR3 | x2 | RDNA4 hardware only |
| `XESS` | temporal, ML | as FSR3 | XeSS-FG | Intel; DP4a path runs on any GPU, XMX on Arc |
| `DLSS` | temporal, ML | as FSR3 | x2..x4 | NVIDIA RTX only; through NVIDIA's NGX / Streamline |

## 2. What an application must be able to give (the honest part)

* **Spatial** providers only need the finished colour image. They work on any renderer and on any game, including the translated 32-bit D3D9 game: render at a lower size,
  upscale to the window. This is the first tier and the one that needs no engine data.
* **Temporal** providers (FSR 2/3/4, XeSS, DLSS) need, every frame, a **jittered** projection, the **depth** buffer, **motion vectors** and the exposure. A modern engine writes
  them. The legacy Direct3D 9 layer sees depth (it owns the depth buffers) and the camera matrices (set through transforms and shader constants), so it can reconstruct motion
  for the **static scene** from depth plus the previous and current camera; it cannot know the motion of **moving objects** (cars, traffic) unless the game's own code writes a
  velocity. Expect ghosting on moving objects until that exists. Which games can do this is a decision of the legacy layer, not of this API.
* **Frame generation** is the same story: it needs motion vectors (or an optical-flow pass) and a pacing-aware present. With only colour it degrades to optical-flow interpolation,
  which is what driver-level interpolation does; quality and latency are worse and the provider says so in `reason`.
* Native SDKs (FSR2+/DLSS/XeSS) record into the **native command list** of D3D12 or Vulkan. bgfx has no public entry point for that. A provider therefore needs either the gfx
  session's native hook (`nue_gfx_get_native`, a bgfx callback point) or a bgfx patch; this is the real work item and it is on the gfx side. Until then only providers that
  are plain bgfx views (the spatial ones) can be real.

## 3. Licensing and distribution

Not verified here, check before bundling anything: FSR (FidelityFX SDK) and CAS/NIS are MIT; XeSS and DLSS come under their vendors' own licences and runtime libraries
(`nvngx_dlss.dll`, `libxess.dll`). The public repository must not contain them. They are **optional plugin modules** loaded at run time (`nue_upscale_load_plugin` is not part of
0.1.6; the internal registry `nue_internal_register_upscaler` is what a plugin or the gfx session calls). A machine without the module reports `available = false` with the reason.

## 4. Threads and lifetime

`nue_upscale_create/destroy/set_*` on any thread; `nue_upscale_dispatch` on the render thread of the `nue_gfx` (the thread that created it), once per frame, before the
present. A handle belongs to one `nue_gfx`; `NUE_GFX_NOTIFY_DEVICE_RESET` invalidates its GPU resources: the provider recreates them on the next dispatch (the handle stays valid).
Handles are destroyed with their gfx context.

## 5. Plan

Who does what: **core** = the API, the registry and the plumbing (`src/core/upscale.cpp`); **upscale module** (`src/upscale`, its own session, see its README) = every provider, one
file each, including the adapters of the vendor SDKs; **gfx** = only what the providers need from bgfx and the OS graphics API (an access point to bgfx views/programs/textures and the
native command hook); **legacy D3D9 layer** = the temporal inputs.

1. (done in 0.1.6) API, registry, quality tables, jitter sequence, validation of inputs, `NONE`, tests with a fake provider. (done after 0.1.6) the module `src/upscale` with the
   build wiring (`nue_upscale_obj`) and `BILINEAR` as a registered placeholder that reports "planned" and refuses to run.
2. gfx: the access point to bgfx (create a view and program, draw a full-screen triangle sampling a texture id into another) and the render-size plumbing in `nue_gfx` (backbuffer at output
   size, scene at render size). upscale module: the spatial providers on top of it (`BILINEAR`, `BICUBIC`, `LANCZOS`, `CAS`, `FSR1`, `NIS`). This already gives the 64-bit game an upscaling
   option that needs nothing from its engine.
3. gfx: native command hook for D3D12/Vulkan. upscale module: plugin modules `FSR2/3` first (open source), then `XESS`, `DLSS`.
4. Legacy D3D9 layer: depth and camera matrices to the temporal providers; velocity for moving objects is open.
5. Frame generation providers (FSR3 FG, XeSS-FG, DLSS FG) after 3.
