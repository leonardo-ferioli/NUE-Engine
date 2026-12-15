# src/upscale: the providers of `include/nue/upscale.h`

One file per provider. The API, the registry, quality factors, render size, jitter and input validation are the core's (`src/core/upscale.cpp`,
contract in `src/core/internal/upscale_provider.h`); a provider here only does the GPU work and answers "can I run on this machine".
Design and plan: `docs/UPSCALING.md`.

## Add a provider

1. Copy `bilinear.cpp`, give the table its `nue_upscaler` id (`NUE_UPSCALER_PLUGIN_BASE + n` for ids that are not in the public enum).
2. `probe` is called for every `nue_upscale_list` / `create`: set `caps` (spatial or temporal, what it needs, sharpen, frame generation), `renderers`, `max_framegen`,
   `version`, `available`, and a `reason` whenever it is not available or has a caveat. It must be cheap and must not create GPU objects.
3. `create` receives the validated descriptor and the render size; `configure` is called when the output size, quality or frame generation change; `dispatch` runs on the
   render thread of the `nue_gfx` with the inputs the core already checked against `caps`; `destroy` frees the state. After `NUE_GFX_NOTIFY_DEVICE_RESET` rebuild GPU
   resources on the next dispatch.
4. Add the file to `CMakeLists.txt` here and the table to `builtin.cpp`.
5. Test with the fake-provider pattern of `tests/test_upscale.cpp`; a real GPU check belongs to the gfx tests.

## What does NOT go in here

* Vendor SDKs and their binaries (FSR 2/3/4 libraries, XeSS, DLSS/NGX/Streamline): optional **plugin modules** loaded at run time, registered with
  `nue_internal_register_upscaler` from their own entry point. Nothing licensed is committed to this public repository.
* Window, device, swapchain and bgfx initialisation: the gfx module. This module consumes what it exposes (bgfx views and programs, and the native command hook for
  D3D12 / Vulkan once it exists).

## Ownership

The upscale module has its own session. The core owns the header, the registry and the tests of the plumbing; the gfx session owns the bgfx / native access point this
module uses; the legacy D3D9 layer decides which temporal inputs (depth, camera matrices, velocity) it can feed.
