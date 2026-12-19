# src/upscale: the providers of `include/nue/upscale.h`

The API, the registry, quality factors, render size, jitter and input validation are the core's (`src/core/upscale.cpp`, contract in
`src/core/internal/upscale_provider.h`); a provider here only does the GPU work and answers "can I run on this machine". Design and plan: `docs/UPSCALING.md`.

## What is here

| file | providers | status |
|---|---|---|
| `spatial.cpp` | `BILINEAR`, `BICUBIC` (Catmull-Rom), `LANCZOS` (a = 3), `CAS` (FidelityFX CAS), `FSR1` (FidelityFX EASU + RCAS), `NIS` (NVIDIA Image Scaling 1.0.3), `SGSR1` (Qualcomm Snapdragon GSR 1) | real: bgfx views + precompiled shaders; available on any live renderer (D3D11/12, Vulkan, Metal, OpenGL, GLES); not available on NOOP or in a build without `NUE_WITH_GFX` |
| `fsr2/fsr2.cpp`, `fsr2/ffx/`, `fsr2/shaders/` | `FSR2` (AMD FidelityFX FSR 2.2.1) | real: AMD's shaders unchanged on bgfx compute, available on live D3D11/12, Vulkan, Metal renderers with compute; verified offscreen on D3D11/12/Vulkan |
| `sgsr2.cpp`, `shaders/fs_sgsr2_*.sc` | `SGSR2` (Qualcomm Snapdragon GSR 2, 2-pass fragment variant) | real: two fragment passes + copy, available on every live renderer (D3D11/12, Vulkan, Metal, OpenGL, GLES); verified offscreen on D3D11/12/Vulkan |
| `arm_asr/arm_asr.cpp`, `arm_asr/ffxm/`, `arm_asr/shaders/` | `ARM_ASR` (Arm Accuracy Super Resolution 25.06) | real: Arm's shaders unchanged on bgfx compute (its fragment passes as compute shaders), available on live D3D11/12, Vulkan, Metal renderers with compute; verified offscreen on D3D11/12/Vulkan |
| `anf/anf.cpp`, `anf/public/`, `runtimes/anf/` | `ANF` (Qualcomm Adreno Neural Fusion, machine-learning super resolution) | Android + Vulkan + Adreno only, Qualcomm's `libanf.so` (in the repository) loaded at run time; compiled only by the Android CI, never run (see below); elsewhere registered with its reason |
| `fsr_temporal.cpp` | `FSR3` | registered, never available yet: the probe reports the renderer in use, and why it cannot run (see below) |
| `xess/xess.cpp`, `xess/inc/`, `runtimes/xess/` | `XESS` (Intel XeSS) | Direct3D 12 through Intel's `libxess.dll` (in the repository, loaded at run time); runs here on AMD but its output is corrupted, so it is offered on Intel GPUs only (see below); D3D11 / Vulkan not wired |
| `metalfx/metalfx.mm`, `metalfx/metalfx_other.cpp` | `METALFX_SPATIAL`, `METALFX_TEMPORAL` (Apple MetalFX) | Apple + Metal renderer, macOS 13 / iOS 16, MetalFX.framework weak-linked; never compiled with gfx or run (see below); elsewhere registered with its reason |
| `vendor_runtime.cpp` | `DLSS` | registered, never available yet: the probe reports the renderer, the GPU vendor and whether the runtime is next to the game (see below) |
| `probe_util.h` | per-device facts for probes | renderer in use, PCI vendor, compute, "runtime next to the executable" (never loads it) |
| `reference.h` | CPU reference of the seven spatial filters | the exact math of the shaders; used by `tests/upscale/test_providers.cpp` (CPU) and `tests/upscale/gpu/test_providers.cpp` (GPU vs CPU) |
| `nis_coefficients.h` | NIS filter tables (`coef_scale`, `coef_usm`) | NVIDIA's data, MIT |
| `shaders/*.sc`, `shaders/generated/*.bin.h` | the fragment shaders and their compiled form (DXBC, DXIL, SPIR-V, GLSL 330, ESSL 300, Metal) | regenerate with `tools/upscale/compile_shaders.ps1` after editing a `.sc` (instructions inside); the headers are committed, building never needs shaderc |
| `THIRD_PARTY_NOTICES.md` | AMD (FSR 1, CAS, FSR 2), Arm / AMD (Arm ASR) and NVIDIA (NIS) MIT notices, Qualcomm (SGSR 1, SGSR 2) BSD-3-Clause notice | the ported files repeat their notice |

Provider details:

* **Inputs**: colour only (`nue_upscale_desc.provides = 0` is enough). `output` is a bgfx texture created with `BGFX_TEXTURE_RT`, or
  `NUE_UPSCALE_OUTPUT_BACKBUFFER` (API 0.1.7) to draw into the back buffer of the `nue_gfx`. `output_x` / `output_y` (API 0.1.10) place the
  `output_width` x `output_height` result inside the target (a letterbox rectangle); only the view rectangle moves, the pixels outside are not touched.
  `color_width` / `color_height` (API 0.1.11): the real size of the colour when the game draws at its own resolution; the spatial providers use it as the source
  size (CAS, which never scales, refuses a colour that is not the output size).
* **Sampling convention**: output pixel (x, y) reads the source at `(x + 0.5) * src / dst - 0.5`, clamp to edge; row 0 of a render target is row 0 of the output on
  every renderer (the triangle's texture coordinates follow `bgfx::Caps::originBottomLeft`).
* **HDR** (`NUE_UPSCALE_HDR`): BILINEAR, BICUBIC and LANCZOS (clamped to 65504). CAS, FSR1, NIS and SGSR1 are SDR-only formulas (they clamp to 0..1) and refuse HDR in
  `create`. FSR 1 expects perceptual (gamma-encoded) colour, as AMD documents.
* **Sharpness** (`nue_upscale_desc.sharpness`, 0..1): CAS (FidelityFX `sharpness`), FSR1 (RCAS: `2 * (1 - sharpness)` stops, 1 = sharpest), NIS (NIS `sharpness`),
  SGSR1 (Qualcomm's `EdgeSharpness` = 1 + sharpness: 1..2, Qualcomm's default 2 is sharpness 1).
* **Scale**: CAS never scales (render size = output size, the core does that). NIS is defined from 1x to 2x (NVIDIA's limit): its `quality_scale` caps every mode at
  2.0x, so ULTRA_PERFORMANCE renders at half size instead of a third.
* **Ports**: CAS/EASU/RCAS follow `ffx_cas.h` / `ffx_fsr1.h` in full precision (exact reciprocals and square roots instead of the FidelityFX approximations), so they
  are not bit-exact with AMD's shaders. NIS is the NVScaler compute path rewritten per pixel (each fragment reads its own 6x6 luma window instead of a shared tile):
  the same arithmetic, more texture reads (36 colour reads + up to 20 coefficient reads per pixel).
* **Tile GPUs**: on Vulkan, Metal and GLES, a pass whose rectangle is its whole target (no letterbox bars) clears the view instead of loading the target
  (Vulkan `loadOp` CLEAR instead of LOAD: a tiler then reads nothing from memory); every pixel is overwritten without blending, so the image is the same.
  With bars the pass still loads, so the bars survive. Direct3D keeps loading.
* **GPU time**: `nue_upscale_get_stats` fills `gpu_ms` with bgfx's timer of the provider's views in the last frame bgfx reported; bgfx only measures
  per-view times with `BGFX_DEBUG_PROFILER` (`bgfx::setDebug`), otherwise it stays 0.
* **bgfx views**: `248` and `249` (FSR 1 uses both). Draw a native-resolution UI after the upscale in a view above 249. One dispatch per gfx per frame (two
  dispatches in one frame would share the views). To be confirmed with the gfx session (docs/GFX.md has no table of engine views yet).
* **Lifetime**: GPU objects are created on the first dispatch (render thread). `destroy` from any thread parks them; the next dispatch frees them, and so does
  `NUE_GFX_NOTIFY_DESTROYING` when it arrives on the thread that dispatched. It can also arrive on another thread (window destroyed before the gfx): then the
  handles are dropped and bgfx frees them at shutdown. After `nue_gfx_reset_device` (new `generation`) the next dispatch recreates them.

## Verified on a GPU

`tests/upscale/gpu/test_providers.cpp` (ctest `nue_upscale_gpu_providers`, needs `NUE_WITH_GFX=ON`; the tests of `tests/upscale` are added by this module's CMakeLists.txt) runs every spatial provider on a real renderer WITHOUT a
window (`NUE_GFX_OFFSCREEN`), reads the result back and compares it with `reference.h`, plus the destination rectangle. Run on 2026-12-13, Windows x64, AMD Radeon
(integrated): Direct3D 11, Direct3D 12 and Vulkan, worst error 0.76/255 (FSR 1), every pixel within 2/255, bars untouched. Not run: OpenGL (offscreen needs a window),
Metal, GLES, other GPU vendors, 32-bit. SGSR 1 (2026-12-15): worst error 0.67/255 against `reference.h` on the three APIs.

`tests/upscale/gpu/test_temporal.cpp` (ctest `nue_upscale_gpu_temporal`) runs the same battery on every temporal provider: see the FSR 2, SGSR 2 and Arm ASR
sections.

## Example: the legacy D3D9 game (code of the port, not of NUE)

The D3D9 layer (`nue_legacy/d3d9_gfx.hpp`) offers a present hook: it clears the window, then lets the hook draw the game's back buffer into the letterbox rectangle
instead of its own blit. The port's glue, with the menu's saved choice (`nue_upscale_settings`, API 0.1.8):

```cpp
struct Upscaling {
    nue_gfx gfx = nullptr;
    nue_upscale up = nullptr;
    uint32_t w = 0, h = 0;   // the rectangle the handle was made for
};

bool upscale_present(const nue::d3d9::PresentSource& s, void* user) {
    auto* u = static_cast<Upscaling*>(user);
    if (!u->up || u->w != s.w || u->h != s.h) {   // first frame, window resized, or the menu changed the setting (destroy u->up then)
        if (u->up) nue_upscale_destroy(u->up);
        u->up = nullptr;
        nue_upscale_settings st;
        NUE_STRUCT_INIT(&st);
        nue_upscale_settings_load(&st);
        if (NUE_FAILED(nue_upscale_create_from_settings(u->gfx, &st, int32_t(s.w), int32_t(s.h), 0, 0, &u->up))) return false;
        u->w = s.w;
        u->h = s.h;
    }
    nue_upscaler_info info;
    NUE_STRUCT_INIT(&info);
    nue_upscale_get_info(u->up, &info);
    if (info.id == NUE_UPSCALER_NONE) return false;                  // nothing to do: the layer blits as before
    nue_upscale_inputs in;
    NUE_STRUCT_INIT(&in);
    in.color = s.texture_idx;
    in.depth = in.motion = in.exposure = in.reactive = NUE_UPSCALE_NO_TEXTURE;
    in.output = NUE_UPSCALE_OUTPUT_BACKBUFFER;
    in.output_x = s.x;
    in.output_y = s.y;
    in.color_width = int32_t(s.width);                                // the game's own resolution
    in.color_height = int32_t(s.height);
    return nue_upscale_dispatch(u->up, &in) == NUE_OK;               // false: the layer falls back to its blit
}

// after create_gfx_device:  device->set_present_hook(upscale_present, &upscaling);
```

The game keeps choosing its resolution; for the advertised quality, the launcher can set it to `nue_upscale_get_render_size`. Only spatial providers fit this path:
the temporal ones need depth, motion vectors and jitter that this hook does not carry.

## Detection and the game's menu

`nue_upscale_list` is the only source a game menu needs: every provider is listed on every platform with `available` and a `reason` written for the player
(at most 95 characters, never cut; the tests check it), `caps`, `max_framegen` and `version`. A menu shows the available ones as choices and the others greyed
with their reason, plus the quality modes and, when `max_framegen` allows it, frame generation. Nothing in the game hard-codes the list.

## SGSR 1 and SGSR 2 (Qualcomm Snapdragon Game Super Resolution, real)

Source: https://github.com/SnapdragonGameStudios/snapdragon-gsr at commit d926f074bcb9d714e179f1ce0fcb9ee2eeb5074e, BSD-3-Clause (THIRD_PARTY_NOTICES.md).
Host values follow Qualcomm's Vulkan sample (adreno-gpu-vulkan-code-sample-framework, `samples/sgsr`, `samples/sgsr2`, BSD-3-Clause).

* **SGSR 1** (`shaders/fs_sgsr1.sc`, spatial, one pass): Qualcomm's original `sgsr1_shader_mobile.frag`, operation mode RGBA, edge threshold 8/255, the
  correction limited to 23/255 as in Qualcomm's file. The HLSL header `sgsr1_mobile.h` of the same repository carries a different (edge-direction era)
  formula; ported first, it was worse than bilinear on a smooth scene, the GLSL original is better than bilinear (CPU reference, 64x48 -> 128x96, sine
  periods 5 and 9 output pixels: 0.074 vs 0.106 and 0.040 vs 0.047). Qualcomm's `textureGather` stays a hardware gather on Direct3D, Vulkan and Metal
  (an edge pixel reads 4 gathers + 1 bilinear tap) and becomes four texel reads on OpenGL 3.3 / GLES 3.0, which have no gather. Measured here
  (2026-12-18, AMD Vega 8, 1920x864 -> 2400x1080, the Android port's size, edge-rich source, `gpu_ms`): 6.0-6.2 ms with four reads per gather, 5.4-5.7 ms
  with the gather (D3D11 / D3D12 / Vulkan), same pixels (worst 0.50 / 0.67 per 255 against `reference.h` before and after). A phone (Mali) is measured
  on the phone. Precision (the user's decision, 2026-12-18, "Autorizo SGRS en fp16"): colours, weights and sums are `min16float` on Vulkan
  (SPIR-V RelaxedPrecision: 247 decorations in the compiled shader; a Mali / Adreno GPU may run them in 16 bits, as Qualcomm's original GLSL does with
  mediump), positions and texture coordinates stay 32-bit. Direct3D stays 32-bit; Metal and GLES ask for it too, but bgfx's shaderc writes their source
  through SPIRV-Cross as `float` / `highp`, so they stay 32-bit. Some pixels may differ by about 1/255 where the GPU uses 16 bits; the desktop AMD driver
  here keeps 32 bits (same pixels as before), so the 16-bit result is not measured here.
* **SGSR 2** (`sgsr2.cpp`, `shaders/fs_sgsr2_convert.sc`, `shaders/fs_sgsr2_upscale.sc`): the 2-pass fragment variant (Qualcomm recommends it for mobile;
  the compute variants are not ported). Fragment shaders only, so it runs on every bgfx renderer including OpenGL / GLES. Inputs: colour (LDR; HDR is
  refused), depth (0 = near, or 1 = near with `NUE_UPSCALE_INVERTED_DEPTH`, read as 1 - d), motion vectors in render pixels (required; Qualcomm's fallback
  that reprojects depth with camera matrices is not used, NUE has none), the jitter of `nue_upscale_get_jitter` (Qualcomm's sample uses the same Halton
  2,3 - 0.5 sequence and the same sign), fov. No exposure, reactive mask or sharpening. Changes to Qualcomm's code: the history is ignored on a reset (it
  starts uninitialised on Vulkan, and a NaN there survived Qualcomm's blend: Vulkan runs differed until this), clamped texel reads, Qualcomm's
  `minLerpContribution` is 0.3 from the 6th frame after a reset (the sample uses "camera still for more than 5 frames"; the shader already drops it where a
  pixel moves).
* Verified (`tests/upscale/gpu/test_temporal.cpp`, offscreen, AMD Radeon integrated, Direct3D 11 / 12 / Vulkan identical, same scene as FSR 2, 128x96 ->
  256x192): bilinear of one frame 0.106; SGSR 2 after 1 frame 0.221 (its single-frame kernel is narrow), after 48 frames 0.082, panning 0.5 px/frame 0.120,
  jitter of the wrong sign 0.18; moving box 0.073 after 48 frames (0.144 after 1), inverted depth identical, contradicting depth different. FSR 2 on the
  same battery: 0.043 still, 0.064 pan, 0.036 box. GPU time per frame at 960x540 -> 1920x1080 (frame with minus without, median of 32; one run, varies):
  SGSR 2 about 1.2-1.4 ms, FSR 2 about 5.1-5.4 ms on Direct3D 12 and Vulkan (one Vulkan run 2.2 / 11.7); not measurable this way on Direct3D 11. So on this
  machine SGSR 2 costs about a quarter of FSR 2 and resolves about half the detail FSR 2 does on a near-Nyquist scene. Not run: Adreno or any mobile GPU,
  Metal, OpenGL / GLES (offscreen needs a window), a real game.

## Arm ASR (Arm Accuracy Super Resolution, real)

Source: https://github.com/arm/accuracy-super-resolution-generic-library at commit 0501f490bd9946a2e1806b5363d7ab8a9a6a5e0a (release 25.06), MIT
(`arm_asr/ffxm/LICENSE.txt`, THIRD_PARTY_NOTICES.md). Arm ASR is Arm's mobile-optimised derivative of AMD FSR 2.2.2; it is ported the way FSR 2 is:

* `arm_asr/ffxm/` holds Arm's shader headers (`include/gpu`: `ffxm_*.h`, `fsr2/`, `spd/`, `fsr1/ffxm_fsr1.h` for RCAS) and the host table
  `ffxm_fsr2_maximum_bias.h`, unchanged. `arm_asr/ffxm_fsr2_callbacks_bgfx.h` replaces Arm's `ffxm_fsr2_callbacks_hlsl.h`: SRVs are bgfx samplers bound with
  linear clamp (Arm's point-clamp samples become clamped texel reads, Arm's `Gather*Quad` the hardware gather, or four clamped texel reads in GatherRed's
  order on the uint reconstructed depth), UAVs and Arm's render targets are bgfx images in the formats of Arm's resource table, constants are bgfx uniforms.
* `arm_asr/shaders/cs_asr_*.sc`: every pass is a bgfx compute shader. Arm's fragment passes (reconstruct, depth clip, accumulate, RCAS) become compute
  shaders with one thread per pixel of the pass's viewport that call Arm's pass function and store its output struct into images; the luminance pyramid and
  the lock pass were compute already. `arm_asr/arm_asr.cpp` is the host side of Arm's `ffxm_fsr2.cpp` (resources per preset, ping-pong, clears on reset,
  constants, dispatch sizes). Views 240..245 (passes) and 246 (copy of the RGBA16F output into the caller's target at `output_x` / `output_y`).
* Inputs as FSR 2: colour (LDR, or linear HDR with `NUE_UPSCALE_HDR`), depth (0 = near, or 1 = near with `NUE_UPSCALE_INVERTED_DEPTH`;
  `NUE_UPSCALE_INFINITE_FAR`), motion vectors at the render size in pixels, current minus previous (`NUE_UPSCALE_LOW_RES_MOTION` is refused), the jitter of
  `nue_upscale_get_jitter` (same convention as FSR 2), exposure (texture, `exposure_value` or `NUE_UPSCALE_AUTO_EXPOSURE`), reactive mask (optional),
  near / far / fov. `sharpness` > 0 runs RCAS. Render size at least 64 pixels on its longest side. Arm's automatic reactive mask generation is not ported.
* **Shader presets** (Arm's `FFXM_FSR2_OPTION_SHADER_OPT_*`): `NATIVE_AA`, `ULTRA_QUALITY`, `QUALITY` and `CUSTOM` -> Quality; `BALANCED` -> Balanced;
  `PERFORMANCE` and `ULTRA_PERFORMANCE` -> Performance. The render scale stays NUE's (`nue_upscale_quality_scale`); Arm too leaves preset and ratio
  independent. Arm's experimental Ultra Performance preset is not ported. Two host choices differ from Arm's own host:
  * Performance always runs Arm's HDR-colour permutation. In Arm's LDR permutation the Performance accumulate pass lerps the linear history towards the
    tonemapped upsampled colour (`ffxm_fsr2_accumulate.h` `Accumulate()`: only the HDR path tonemaps the history and inverts the result), which on the test
    scene below gave 0.166 after 48 frames against 0.075 after one; LDR colour is valid input of the HDR path (0.059 after 48 frames).
  * The R11G11B10F history of Balanced / Performance is a typed UAV store here (a render target in Arm's fragment pass). On this machine that store does not
    round to nearest (storing the nearest R11G11B10F value first changed the results, which it could not otherwise): the accumulate wrapper stores the
    nearest R11G11B10F value, whatever the store's own rounding.
* **fp16** (`FFXM_HALF`): Arm ships fp16 and NUE keeps it where it compiles. DXBC (`s_5_0`, Direct3D 11) and DXIL (`s_6_0`, Direct3D 12): `FFXM_HALF 1`
  with min16float / min16int (no `FFXM_HLSL_6_2`, so no native 16-bit requirement; whether the driver computes in 16 bits is its choice). SPIR-V (Vulkan)
  and Metal: glslang's HLSL front end folds min16float into float, so Arm's paired fp32 / fp16 overloads collide ("function already has a body"); with
  shaderc's 16-bit mode glslang rejects `abs()` on min16int in Arm's `ffxm_core_hlsl.h` instead. These profiles use Arm's fp32 path (`FFXM_HALF 0`), which
  only supports the Quality preset (its reprojection reads the temporal reactive factor from the history's alpha, which Balanced / Performance store
  elsewhere): on Vulkan and Metal every quality mode runs Quality, and the Balanced / Performance shaders are not built for those profiles (1-byte
  placeholders in the headers, `tools/upscale/compile_shaders.ps1`). The probe's reason says "fp16" or "fp32, Quality preset here".
* FXC (DXBC) rejects Arm's `Accumulate()` with error X3508 (`InitParams` leaves 4 of the 11 fields of `AccumulationPassCommonParams` unset before an `inout`
  call; dxc and glslang accept it): for DXBC only, the accumulate wrapper routes `InitParams` through a function that zero-initialises those fields (nothing
  reads them before Arm sets them). Arm's header is not edited.
* Permutations: HDR colour and inverted depth only for the passes whose Arm code reads them (reconstruct; depth clip and lock for inverted depth;
  accumulate for HDR), the presets only for depth clip (Performance) and accumulate. Arm's sharpening permutation only drops one store in accumulate: one
  shader does both (a uniform skips the store when RCAS follows). 17 compute shaders, 5.2 MB of generated headers.
* Verified (`tests/upscale/gpu/test_temporal.cpp`, offscreen, AMD Radeon integrated, 2026-12-15; Direct3D 11 and 12 identical (fp16), Vulkan (fp32), same
  scene as FSR 2 and SGSR 2, 128x96 -> 256x192, mean error against the scene at output resolution; bilinear of one frame 0.106):
  | Arm ASR (Quality preset, CUSTOM 2x) | Direct3D 11 / 12 | Vulkan | FSR 2 (all three) | SGSR 2 (all three) |
  |---|---|---|---|---|
  | after 1 frame / 48 frames still | 0.049 / 0.039 | 0.049 / 0.040 | 0.049 / 0.043 | 0.221 / 0.082 |
  | with RCAS 0.5 | 0.027 | 0.027 | 0.030 | - |
  | panning 0.5 px/frame | 0.124 | 0.103 | 0.064 | 0.120 |
  | jitter of the wrong sign | 0.18 | 0.18 | 0.17 | 0.18 |
  | moving box 1 / 48 frames | 0.046 / 0.040 | 0.047 / 0.038 | 0.047 / 0.036 | 0.144 / 0.073 |
  | inverted depth: difference from standard | 0.00000 | 0.00000 | 0.00000 | 0.00000 |
  | depth contradicting the flag: difference | 0.0087 | 0.0091 | 0.011 | 0.0010 |
  | same run twice: difference | 0 | 0 | 0 | 0 |
  | HDR x8 (exposure 1/8): still / RCAS / box, inverted depth | 0.043 / 0.031 / 0.043 | 0.043 / 0.031 / 0.041 | 0.046 / 0.033 / 0.040 | refused |

  Presets at NUE's scale of the mode that selects them (Direct3D; still 48 frames, pan, moving box 48 frames; bilinear of one frame at that scale): Quality
  1.5x 0.024 / 0.101 / 0.030 (bilinear 0.060), Balanced 1.7x 0.062 / 0.087 / 0.052 (bilinear 0.076; its first frame is 0.052: the 6-bit mantissas of the
  R11G11B10F history cost more than the accumulation gains on this near-Nyquist scene, 0.045 with an RGBA16F history in an experiment), Performance 2x
  0.059 / 0.097 / 0.051. On Vulkan the same modes (Quality preset) give 0.024 / 0.067 / 0.026, 0.031 / 0.084 / 0.029, 0.040 / 0.103 / 0.038. Arm ASR
  follows a slow pan clearly worse than FSR 2, with fp16 above a bilinear frame, although its motion code is FSR 2's apart from Arm's gathers and preset
  switches (the moving box is on par with FSR 2): the cause is not isolated. GPU time per frame at 960x540 -> 1920x1080 (frame with minus without, median
  of 32; two runs, they vary): Direct3D 12 Quality 6.9-10.2 ms, Performance 6.6-8.6 ms (FSR 2 7.6-11.8, SGSR 2 2.8-3.0); Vulkan Quality (fp32) 8.4-10.2 ms
  (FSR 2 7.4-10.2); not measurable this way on Direct3D 11. On this AMD integrated GPU Arm ASR costs about what FSR 2 costs (a little less on Direct3D
  12, a little more with Vulkan's fp32 path): its savings target mobile GPUs.
* Not verified: Mali, Adreno or any mobile GPU (the hardware Arm ASR is tuned for), Metal (compiled only), OpenGL / GLES (not a target: Arm's GLES 3.2
  path is not ported), Arm's own Vulkan backend as a reference, a real game. The legacy D3D9 game gives no motion vectors for its cars, so a temporal
  upscaler ghosts them there.

## MetalFX (Apple, never compiled with the graphics module, never run)

MetalFX is Apple's system framework (MTLFXSpatialScaler, MTLFXTemporalScaler; macOS 13 / iOS 16 and later; `supportsDevice:` per GPU): nothing of Apple's is in
the repository. `metalfx/metalfx.mm` (Objective-C++, ARC) links `MetalFX.framework` weakly, so libnue still loads on older systems and the probe says why.
* **What it does**: inside a gfx native pass after view 240 it takes the `id<MTLTexture>` of each bgfx texture and bgfx's `id<MTLCommandBuffer>`, creates the
  scaler with the real pixel formats on first use (again when sizes or formats change), sets the textures and the frame's values and calls
  `encodeToCommandBuffer:`. The output is this provider's RGBA16F texture (render target + shader write); view 241 copies it into the caller's target.
  Spatial: colour only, "perceptual" for SDR, "HDR" with `NUE_UPSCALE_HDR`. Temporal: colour, depth, motion (`motionVectorScale` -1 so the vectors point to
  the previous frame), jitter, `depthReversed` from `NUE_UPSCALE_INVERTED_DEPTH`, auto exposure from `NUE_UPSCALE_AUTO_EXPOSURE`, reset.
* **Needs**: the Metal side of the gfx native API (texture -> `id<MTLTexture>` with its `MTLTextureUsage` in `state`, a native pass with bgfx's command buffer
  after its encoders end) is on origin/gfx 9ca0200 with an `ios-arm64-gfx` CI job (compiled, never run); this branch gets it when gfx reaches core. Until
  then CI compiles only the no-gfx half of `metalfx.mm`. Each texture's usage is checked against `colorTextureUsage` / `depthTextureUsage` /
  `motionTextureUsage` / `outputTextureUsage` before encoding (the reason names the texture); the storage mode is not reported by gfx and not checked.
* **Not verified**: compiled nowhere with gfx, run nowhere (no Mac here); the jitter and motion-vector signs; that bgfx's Metal textures carry the usage and
  storage MetalFX checks. Nothing of MetalFX is tested on real hardware until the user runs it on a Mac or an iPhone.

## Adreno Neural Fusion (ANF, Android + Adreno, not run anywhere yet)

Source: https://github.com/SnapdragonGameStudios/adreno-neural-fusion at commit 2f29921da1453acd2fa428cfa05db15e9ef39a85. The public headers (`anf/public/*.h`,
copied unchanged) are BSD-3-Clause; the SDK itself is the binary `lib/arm64-v8a/libanf.so` under the "QTI No-Login Binary License": redistribution in binary
form only, only on platforms with a Qualcomm chip, its licence file must ship with it, no reverse engineering. NUE contains and redistributes none of it.
* **Runtime in the repository** (the user's decision, confirmed 2026-12-15): `runtimes/anf/jniLibs/arm64-v8a/libanf.so`, 9.0 MB, unmodified, git blob
  617d1946c6e1537691aae9d2fc12de8d74175c14 of adreno-neural-fusion 2f29921, SHA-256 284e8a1e0ec0a572eb56b1d06c778def9db0cd09e4ea20564caaa9612089384c) with
  `runtimes/anf/LICENSE.txt` (QTI No-Login Binary License), which must accompany it. It has to be inside the APK next to libnue.so: packaging it in the AAR
  is the Android module's (asked of nue-android); `cmake --install` of an Android arm64 build puts it in `lib/` with its licence.
* **What `anf/anf.cpp` does** (Qualcomm's INTEGRATION-GUIDE.md): a gfx pre-device hook (registered by `nue_upscale_builtin_providers`) loads `libanf.so`
  before the Vulkan device exists, creates the ANF instance, and requests the instance / device extensions ANF reports (`nue_gfx_add_vulkan_extension`). On
  the first dispatch, inside a gfx native pass, it registers bgfx's Vulkan device (`SetInstanceClientAPIAdapterInfo`), asks `IsTechniqueSupported`, checks the
  formats / usage / external-memory requirements of every resource against the bgfx images, and creates the technique in recorded mode. Every frame: a bgfx
  pass turns NUE's motion vectors (render pixels) into ANF's UV displacement (`shaders/fs_anf_motion.sc`, view 240), ANF records into bgfx's command buffer
  after view 240, a bgfx pass copies ANF's RGBA16F output into the caller's target (view 241). Only 2x exists (ANF's single quality mode): `quality_scale`
  is 2 for every mode and the output must be exactly twice the render size. HDR, inverted depth and output-size motion vectors are refused (ANF has no
  such options). Frame generation (`anf_fg.h`) is not wired.
* **Hook timing**: `nue_init` builds the upscale registry (core 9ea2fa5), so the pre-device hook is registered before any `nue_gfx_create`; a gfx created
  before `nue_init` would miss it, and the probe would say so.
* **Not verified at all**: it is only compiled for Android (CI); NUE has never run on an Android device, and this needs an Adreno GPU with `libanf.so`.
  Assumptions that only a device can confirm: the jitter sign (passed as NUE's), that the images bgfx creates carry the usage ANF asks for, that ANF does
  not ask for external-memory images (if it does, the probe reason says so and nothing is drawn), and the four-frame delay before a technique is destroyed.
  The bgfx objects of a handle destroyed outside the render thread stay until bgfx shuts down.

## FSR 2 (real) and FSR 3 (blocked)

* **FSR 2** (2.2.1, AMD, MIT-form licence, `fsr2/ffx/LICENSE.txt`). AMD's shader headers are copied unchanged into `fsr2/ffx/`; `fsr2/ffx_fsr2_callbacks_bgfx.h`
  replaces AMD's `ffx_fsr2_callbacks_hlsl.h` (SRVs as bgfx samplers, UAVs as bgfx images, constants as bgfx uniforms), `fsr2/shaders/cs_fsr2_*.sc` are AMD's seven
  passes as bgfx compute shaders, `fsr2/fsr2.cpp` is the host side of AMD's `fsr2Dispatch` (resources, ping-pong, clears, constants, dispatch sizes). bgfx's shaderc
  takes HLSL for DXBC/DXIL and, through glslang's HLSL front end, for SPIR-V and Metal, so AMD's code needs no translation. Views 240..245 (passes) and 246 (copy
  of FSR 2's RGBA16F output into the caller's target at `output_x` / `output_y`).
  * Inputs: colour (LDR, or linear HDR with `NUE_UPSCALE_HDR`), depth (0 = near, or 1 = near with `NUE_UPSCALE_INVERTED_DEPTH`; `NUE_UPSCALE_INFINITE_FAR`
    for an infinite far plane), motion vectors at the render size in pixels (current minus previous position; `NUE_UPSCALE_LOW_RES_MOTION`, vectors at the
    output size, is refused for now), the jitter of `nue_upscale_get_jitter` (the colour at pixel i shows the scene at i + 0.5 - jitter, i.e. the projection is
    moved by +jitter), exposure (texture, `exposure_value` or `NUE_UPSCALE_AUTO_EXPOSURE`), reactive mask (optional), near/far/fov for the depth model (the order
    of near and far does not matter, as in AMD's code). `sharpness` > 0 runs RCAS. Render size at least 64 pixels on its longest side.
  * Permutations: AMD's `FFX_FSR2_OPTION_HDR_COLOR_INPUT` and `FFX_FSR2_OPTION_INVERTED_DEPTH`, compiled only for the passes whose code reads them
    (`fsr2/shaders/*_hdr.sc`, `*_inv.sc`, `*_hdr_inv.sc`: reconstruct, depth clip, lock, accumulate); `fsr2.cpp` picks them from the desc flags and rebuilds
    its programs when `nue_upscale_configure` changes them. For HDR output, give an RGBA16F (or other float) target: an 8-bit target clamps to 0..1.
  * Verified (`tests/upscale/gpu/test_temporal.cpp`, offscreen, AMD Radeon, Direct3D 11 / 12 / Vulkan identical): a scene with detail finer than the render
    resolution, 128x96 -> 256x192, mean error against the scene at output resolution: bilinear of one frame 0.106, FSR 2 after 1 frame 0.049, after 48 frames
    0.043 (0.030 with RCAS), panning 0.5 px/frame with exact motion vectors 0.064; the same run with the jitter's sign flipped gives 0.17 (the convention is the
    right one). A near box moving 1.5 px/frame over a far static background (disocclusion): 0.047 after 1 frame, 0.036 after 48; with inverted depth the
    output is identical (mean difference 0.00000), with depth that contradicts the flag it changes (0.011) and gets worse (0.038). HDR (scene x8 in RGBA16F,
    exposure 1/8): 0.046 still, 0.033 with RCAS, values above 1 kept (largest 5.95); without the exposure AMD's tonemapped history gives 0.059. Not run: Metal (compiled only), other GPU vendors, a real game (the D3D9 layer gives no motion vectors for moving objects: they would ghost).
* **FSR 3** (AMD FidelityFX SDK: upscaler 3.1.x, frame generation): the SDK licence allows redistribution in **binary form only** and forbids reverse
  engineering, so nothing of it can be ported here. FSR 3 would load the SDK runtime at run time, D3D12 / Vulkan only, through the gfx native hook (API 0.1.9);
  frame generation also replaces the swap chain (proxy `IDXGISwapChain4` / replaced `VkSwapchainKHR`), gfx-side work. Not on iOS (no Metal backend).

## XeSS (Direct3D 12, runtime supplied by the game) and DLSS (blocked)

Licences, checked on 2026-12-15 in the vendors' repositories (full notes with quotes: the session notes `upscale-xess-dlss-research.md`):
* **XeSS** (intel/xess): the public headers are MIT since commit de0fb9c1c510661c571164e1418ceca8101dab69 ("Update license to MIT for public headers
  only"; the v3.0.2 release tag still has Intel's proprietary header text). `xess/inc/xess.h` and `xess_d3d12.h` are copied unchanged from that commit with
  `xess/inc/MIT.txt`. The runtime (`libxess.dll` for D3D12 / Vulkan, `libxess_dx11.dll` for D3D11) is under the Intel Simplified Software License:
  redistribution in binary form only, unmodified, with Intel's copyright notice and terms (and `third-party-programs.txt`), no reverse engineering. NUE does
  not contain it; the user decides whether a game ships it.
* **DLSS through NGX** (NVIDIA/DLSS v310.9.16): headers `LicenseRef-NvidiaProprietary`, the RTX SDK licence forbids subjecting the SDK to an open-source
  licence, and the NGX entry points are in NVIDIA's static library (`nvsdk_ngx_*.lib`) that would have to be linked into libnue: not possible in this MIT
  repository and not "load if present".
* **DLSS through Streamline** (NVIDIA-RTX/Streamline v2.14.16): headers MIT (except `sl_nvperf.h`); the game ships NVIDIA's signed `sl.interposer.dll`,
  `sl.common.dll`, `sl.dlss.dll` and `nvngx_dlss.dll` (RTX SDK licence: NVIDIA GPUs only, NVIDIA's notice / marks, notify NVIDIA before a commercial release).

XeSS (`xess/xess.cpp`):
* **Runtime in the repository** (the user's decision, confirmed 2026-12-15 knowing its size): `runtimes/xess/win-x64/libxess.dll`, 77.8 MB, from the official release
  https://github.com/intel/xess/releases/tag/v3.0.2 (`XeSS_SDK_3.0.2.zip`, `bin/libxess.dll`, file version 2.0.2.68, Authenticode signature by Intel
  Corporation valid, SHA-256 251659dd84a3e84de67c886a4186e01f3eca49b00641906fe38bb6b807e5d5b7), unmodified, with `runtimes/xess/LICENSE.txt` and
  `third-party-programs.txt` from the same zip, which must travel with it. CMake copies it next to the upscale GPU tests and `cmake --install` puts it in
  `bin/` with its licences in `share/licenses/xess` (Windows x64). It needs the MSVC runtime 14.40 or later.
* **What it does**: loads `libxess.dll` from the executable's directory only (full path), and inside a gfx native pass on bgfx's command list creates the
  context (`xessForceLegacyScaleFactors`: XeSS's input size per mode equals NUE's 1.3 / 1.5 / 1.7 / 2.0 / 3.0; `xessSetVelocityScale(-1, -1)`: XeSS takes
  previous minus current), initialises it (LDR unless `NUE_UPSCALE_HDR`, inverted depth, auto exposure from the desc flags), and every frame transitions the
  resources to the states XeSS requires and back, executes, and copies its RGBA16F output into the caller's target. Exposure / reactive textures and
  output-size motion vectors are not wired (refused). Direct3D 11 (Intel-only DLL) and Vulkan (XeSS needs device features when bgfx creates its device) are
  not wired: the probe says so.
* **Measured on this machine, and why it is Intel-only for now**: on an AMD Radeon Vega 8 (Ryzen 4000 "Renoir", PCI 1002:1636, GCN, wave64, driver
  27.20.14078.2007), Direct3D 12, XeSS runs and reports no error but computes wrong pixels: mostly 0, in a regular pattern, even on a flat grey image,
  growing with the scale factor and with history (flat grey at 960x540 -> 1920x1080: 2x 20% after 1 frame / 27% after 32; 1x 0% / 1.9%), and depending on
  the jitter sign. **Cause: that GPU / driver, not NUE and not XeSS.** `tools/upscale/xess_d3d12_check.cpp`, a minimal Direct3D 12 program without bgfx or
  NUE (own device, textures in the states Intel's guide requires, output in the colour's format), gives the same 20% on that GPU, and 0% on WARP
  (Microsoft's software Direct3D 12 renderer, which does not use the AMD driver), at 2x and 1.5x, with RGBA8 and RGBA16F colour, over 8 frames. The D3D12
  debug layer could not be used (the Windows "Graphics Tools" feature is not installed). XeSS's guide asks non-Intel GPUs for SM 6.4 with hardware DP4a;
  this GCN iGPU reports SM 6.5, and `dot4add_i8packed` / `dot4add_u8packed` compute right on it (65,536 random cases each, 0 wrong), so the wrong result
  comes from another part of XeSS's kernels, which cannot be narrowed further without disassembling Intel's shaders (their licence forbids it). Every
  XeSS version tried fails the same way on that GPU and passes on WARP (flat grey, 2x, 1 frame / 32 frames): 3.0.2 (DLL 2.0.2.68), 2.1.1 (2.0.2.68) and
  1.3.1 (1.3.1.32) 20.0% / 27.2% wrong; 1.2.0 (1.2.0.13) and 1.1.0 (1.1.0.21) 50.0% / 50.0%. XeSS on Vulkan cannot run there: the AMD Vulkan driver
  (20.40.78.02) lacks what XeSS needs and xessVKCreateContext returns XESS_RESULT_ERROR_UNSUPPORTED_DEVICE. Not tried: another AMD driver (the installed
  one is the Surface OEM package). Other non-Intel GPUs (AMD RDNA, NVIDIA) are untested, so the probe offers XeSS on Intel GPUs only and says why elsewhere
  ("Intel GPUs only: XeSS computed wrong pixels on the AMD driver tested (Vega)"); AUTO never picks it there. Run the check tool on another GPU before
  opening it up. NUE's output texture now takes the colour's format, as Intel's guide requires (it made no difference on this GPU).

DLSS (`vendor_runtime.cpp`): still a probe (NVIDIA adapter, Streamline or `nvngx_dlss.dll` next to the executable). The Streamline route is the only one that fits
this repository; what it needs that NUE does not have yet: `slInit` before the device (possible now: a gfx pre-device hook registered from the registry
`nue_init` builds), the swap chain upgraded through `slUpgradeInterface` (Streamline's present hook: a gfx-side change), a Vulkan device created
after `slInit` with Streamline's extensions and queues, an NVIDIA application id, and an NVIDIA RTX GPU to test on (this machine has none).

## Add a provider

1. Write the `nue_upscaler_ops` table (`NUE_UPSCALER_PLUGIN_BASE + n` for ids that are not in the public enum) and add it to `builtin.cpp`.
2. `probe` is called for every `nue_upscale_list` / `create`: set `caps` (spatial or temporal, what it needs, sharpen, frame generation), `renderers`, `max_framegen`,
   `version`, `available`, and a `reason` whenever it is not available or has a caveat. It must be cheap and must not create GPU objects.
3. `create` receives the validated descriptor and the render size; `configure` is called when the output size, quality or frame generation change; `dispatch` runs on the
   render thread of the `nue_gfx` with the inputs the core already checked against `caps`; `destroy` frees the state. After `NUE_GFX_NOTIFY_DEVICE_RESET` rebuild GPU
   resources on the next dispatch.
4. Add the file to `CMakeLists.txt` here. A new spatial filter: a `.sc` in `shaders/`, its CPU twin in `reference.h`, regenerate the headers, a case in `spatial.cpp`.
5. Test without a GPU in `tests/upscale/test_providers.cpp` (reference pixels, table, entry points); the fake-provider pattern of `tests/test_upscale.cpp` covers
   the registry; a real GPU check belongs to the gfx tests.

## What does NOT go in here

* Vendor SDKs and their binaries (FSR 2/3/4 libraries, XeSS, DLSS/NGX/Streamline): optional **plugin modules** loaded at run time, registered with
  `nue_internal_register_upscaler` from their own entry point. Nothing licensed is committed to this public repository.
* Window, device, swapchain and bgfx initialisation: the gfx module. This module consumes what it exposes (`nue_gfx_get_native`, listeners) and bgfx's public API.

## Ownership

The upscale module has its own session. The core owns the header, the registry and the tests of the plumbing; the gfx session owns the bgfx / native access point this
module uses; the legacy D3D9 layer decides which temporal inputs (depth, camera matrices, velocity) it can feed.
