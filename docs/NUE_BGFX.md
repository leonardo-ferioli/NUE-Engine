# NUE's own bgfx (`third_party/nue_bgfx`)

A copy of bgfx, bx, bimg and bgfx.cmake that is ordinary source of this repository. It exists for two reasons: NUE's patches to bgfx become commits instead of text edits
made at configure time, and bgfx can grow what a Direct3D 11 style renderer needs (`<bgfx/nue_d3d.h>`, below). It is not a rewrite: everything upstream has keeps working.

## Selecting it

| | |
|---|---|
| `-DNUE_BGFX_FORK=OFF` (default) | the submodule `third_party/bgfx.cmake`, patched at configure time by `cmake/NueBgfxPatch.cmake`, as before |
| `-DNUE_BGFX_FORK=ON` | `third_party/nue_bgfx` |

`cmake/NueBgfxSource.cmake` holds the option and is included by `cmake/NueGfx.cmake` and `src/legacy/d3d9/CMakeLists.txt`; one build tree has one bgfx, never both.
Making the fork the default is a decision of the user, not made yet. Use another build folder for each: `cmake --preset windows-x64-gfx -B build/x64-fork -DNUE_BGFX_FORK=ON`.

## Where it comes from

Fetched on 2026-12-25 from the four official repositories, the newest commit of each. The first commit of the fork (`git log --diff-filter=A -- third_party/nue_bgfx/README.md`)
is the untouched copy: `git diff <that commit> -- third_party/nue_bgfx` is everything NUE changed.

| Component | Upstream | Commit | Date | Licence |
|---|---|---|---|---|
| bgfx.cmake | https://github.com/bkaradzic/bgfx.cmake | `bde764cb5c705241fb9cb1bab22cc9e7327e61cb` | 2026-12-17 | CC0 1.0 (`LICENSE`) |
| bgfx (API 178) | https://github.com/bkaradzic/bgfx | `7a22023ed4c092bc51bede4d9ca9536dba45eef3` | 2026-12-25 | BSD-2-Clause (`bgfx/LICENSE`) |
| bx | https://github.com/bkaradzic/bx | `c2be5e0797dcca980bbaa9cd78ad55b643108f6f` | 2026-12-24 | BSD-2-Clause (`bx/LICENSE`) |
| bimg | https://github.com/bkaradzic/bimg | `a5c0eb2f4fbbdc65f9e985231c6c2b5329cebf39` | 2026-12-24 | BSD-2-Clause (`bimg/LICENSE`) |

The submodule stays at bgfx `fd541f05` (API 166), see `docs/THIRD_PARTY_GFX.md`.

Third-party code inside the copy, each with its licence file or header: in `bgfx/3rdparty` directx-headers (MIT), khronos (Apache-2.0 OR MIT), metal-cpp (Apache-2.0),
mini_video (MIT), renderdoc_app.h (MIT), spirv-cross (Apache-2.0 OR MIT; used by `src/legacy/d3d9`); in `bimg/3rdparty` astc-encoder (Apache-2.0).

Left out (nothing in NUE uses it): bgfx's examples except the four `*.bin.h` shaders of the imgui sample (tests and samples include them), tools, language bindings, docs,
tests, makefiles and scripts other than `bgfx.idl`; `bgfx/3rdparty` cgltf, d3d4linux, dawn, dear-imgui, glslang, iconfontheaders, l-smash, meshoptimizer, native_app_glue,
sdf, spirv-headers, spirv-tools, stb; `bimg/3rdparty` everything but astc-encoder; `bx/3rdparty` catch. For that reason the shader compiler (shaderc), the examples and the
WebGPU renderer cannot be built from the fork.

## NUE's patches: what became of each

Every edit of `cmake/NueBgfxPatch.cmake` is now a commit; the code keeps its `NUE-PATCH:<id>` marks.

| Commit | Edits | Result |
|---|---|---|
| native passes and the native object behind a texture | `include`, `p-include`, `frame-*`, `take`, `d3d11-*`, `d3d12-*`, `vk-include`, `vk-texture`, `vk-view`, `vk-end`, `mtl-*` | ported. Direct3D 12 records several views into one command list now, so a pass that is due closes it first |
| views are clipped on the API thread | `view-clip*`, `debug-text-*` | ported, upstream still has the race |
| Android, the window that goes away | `vk-android-window*`, `vk-suspended-swapchain` | ported |
| | `vk-suboptimal-acquire`, `vk-suboptimal-present` | no longer needed: upstream does not recreate the swap chain for VK_SUBOPTIMAL_KHR on Android any more. Pre-rotation needs the opposite and adds its own condition there |
| extra Vulkan extensions | `vk-ext-*` | ported |
| swap chain pre-rotation on Vulkan | `vk-prerotate-*` | ported |
| Vulkan pass merging and render pass statistics | `vk-stats-*`, `vk-rect-merge-break`, `vk-pass-merge*`, `vk-swapchain-seen`, `vk-load-dontcare-*` | ported by hand: upstream resolves multisampled targets inside the pass and places transient textures in shared memory, both limit what can be merged |
| render pass times, counters and names | `vk-pass-times-*`, `vk-aniso-*`, `vk-image-created`, `vk-swapchain-*`, `vk-app-name`, `vk-engine-name` | ported |
| what a Vulkan draw costs | `uniform-version*`, `vk-draw-*`, `vk-pipeline-save`, `vk-depth-bias-*` | ported; `vk-draw-compute`, `vk-draw-constants` and `vk-pipeline-save` by hand |
| | `vk-buffer-update`, `vk-buffer-update-end` | no longer needed: upstream puts a barrier only between copies that overlap. Its counters stay |

Nothing had to be given up. The Metal edits are ported but nobody has compiled them (no Mac here).

## Rendering the way Direct3D 11 does it: `<bgfx/nue_d3d.h>`

`bgfx::nue::d3d` is a second way to use the device bgfx opened, for `legacy_d3d11x`. The header is the reference; this is the idea. The first target is Vulkan on the ARM64 GPUs of phones and
of desktops, x86-64 comes second, from the same code; the Windows PC is where it is tested.

* **Not a frame, a queue.** Command lists are recorded on any thread and run in the order given to `submit()`. `bgfx::frame()` is not involved; both sides use the same GPU queue,
  and what was submitted before `bgfx::frame()` runs before that frame's own commands. A texture made with `TextureFlag::Shared` is also a bgfx texture (`getBgfxTexture`): that is
  how a finished picture gets to the window, to `nue_gfx` or to the upscalers.
* **Slots.** Textures and read-only buffers t0 to t127, samplers s0 to s15, constant buffers b0 to b15, storage views u0 to u63, per stage. A shader comes with a table of its
  descriptors; only the slots in the table are looked at, so slot numbers cost nothing and the limits are about how many one shader uses (`Caps::max...PerStage`).
* **Constants** are buffers with an offset and a size, up to the device's `maxConstantBufferSize` (64 KB on every desktop GPU). There are no named uniforms.
* **Shaders** are SPIR-V. Set and binding numbers may be anything unique in the module. No program objects: stages are set one by one, as in Direct3D 11.
* **Hazards** are found by the renderer: layouts and barriers follow from what is bound and copied, per subresource.
* **Memory.** `Upload` and `Readback` buffers are mapped all the time. `allocTransient` is the cheap way for data that lives as long as one recording, `mapDiscard` is
  Direct3D's "write discard" for a buffer object, and writing through `getPointer` is "no overwrite".
* **Waiting.** `submit` returns a serial; `isComplete` and `wait` are the fences.

Only the Vulkan renderer has it. On the others `getCaps().supported` is false, `reason` says so, every create function returns NULL and the rest does nothing.

A list does the job of the immediate context like this:

```cpp
using namespace bgfx::nue;
d3d::CommandList* ctx = d3d::createCommandList("immediate");
d3d::begin(ctx);
d3d::setShader(ctx, d3d::Stage::Vertex, vs);
d3d::setShader(ctx, d3d::Stage::Pixel, ps);
d3d::setInputLayout(ctx, layout);
d3d::setVertexBuffers(ctx, 0, 1, &vb, &stride, &offset);
d3d::Transient cb = d3d::allocTransient(ctx, sizeof(constants), d3d::getCaps().constantBufferAlign);
memcpy(cb.data, &constants, sizeof(constants));
d3d::setConstantBuffer(ctx, d3d::Stage::Vertex, 0, cb.buffer, cb.offset, sizeof(constants));
d3d::setTextures(ctx, d3d::Stage::Pixel, 101, 1, &albedo);          // t101
d3d::setTargets(ctx, 1, &color, depth);
d3d::drawIndexed(ctx, numIndices);
d3d::end(ctx);
d3d::Serial s = d3d::submit(ctx);      // Flush: end, submit, begin(ctx, true)
```

### What works, item by item

"Tested" means `tests/gfx/d3d` checks the pixels or numbers it gives, without a window, on Vulkan. Interface version 3 (`kInterfaceVersion`).

| | Item | State |
|---|---|---|
| 1 | textures and samplers apart, t0 to t127, s0 to s15, only what the shader uses | tested: 40 textures and 2 buffers in one pixel shader, 16 samplers, arrays of descriptors, empty slots |
| 2 | constant buffers with offset and size | tested: 14 of 4,096 vectors in one pixel shader, dynamically indexed; as storage buffer blocks of 2,048 in the vertex and pixel shader (`ConstantStorage`) |
| 3 | SPIR-V with a table: vertex, geometry, pixel, compute | tested, with what is refused. Hull and domain shaders are not there: `createShader` says so |
| 4 | input layouts | tested: 16 streams, free locations, formats and offsets, step rates 0 to 3, missing elements and streams are zero |
| 5 | every draw | tested: indexed or not, instances, base vertex, first instance, indirect, several, with a count, dispatch, indirect dispatch, arguments written by the GPU, numbers without the base |
| 6 | recorded order, lists from several threads | tested: also the same list submitted again, submits from several threads, objects destroyed while in use |
| 7 | state | tested: 8 targets, blending per target, dual source, two stencil faces, depth bias, depth clip, sample mask, scissor, viewports (several with the geometry shader), read-only depth, comparison samplers, LOD bias and limits, border colours, min/max filters, logic operations, wireframe, alpha to coverage. Not tested: that anisotropy looks right |
| 7b | load, store and resolve actions per target, and what ends a pass | tested, by counting passes, loads and stores (`test_passes`) |
| 8 | views, copies, resolves, clears, updates, mapping, reading back, mips | tested, block-compressed formats, 3D textures, and depth to colour included |
| 9 | fences, occlusion and timestamp queries | tested, nested queries and queries across passes included. Pipeline statistics and stream output queries are not there |
| 10 | memory chosen by the caller | a proposal: `docs/NUE_BGFX_MEMORY.md` |

Each test program runs four times: as the GPU is, with robust buffers, without null descriptors and step rates, and as a small phone: no optional feature and the smallest limits that
Vulkan allows (`Options::minimumLimits`). With the Vulkan validation layer they fail on every error of the layer, and they pass with its synchronization checks too. On 2026-12-25 they passed
on three drivers: AMD's for Windows (integrated GPU, Vulkan 1.2), SwiftShader and lavapipe (both run on the CPU and come with the Android emulator: `VK_DRIVER_FILES`). Not on a phone yet.

```powershell
cmake --build build/x64-fork --target nue_d3d_binding nue_d3d_input nue_d3d_state nue_d3d_resource nue_d3d_sync nue_d3d_passes
$env:VK_LAYER_PATH = "<folder with VkLayer_khronos_validation.json>"; $env:VK_LAYER_VALIDATE_SYNC = "1"
ctest --test-dir build/x64-fork -R nue_d3d_
```

### Phones: passes

A phone's GPU draws in tiles: a pass that begins loads its targets into tile memory, one that ends stores them, and both cost bandwidth and battery. "Render passes" at the top of the header
lists what ends a pass; the renderer makes no pass and no copy of a target on its own. What a caller does with it:

* Give `setTargets` its `TargetActions`: `Clear` or `Discard` what is not needed at the start, `StoreAction::Discard` what nobody reads later (most depth buffers), and `resolve` for multisampled
  targets, whose samples then never leave the tile. Without actions everything is loaded and stored, which is right and slow.
* `StoreAction::Discard` is a promise: if something ends the pass in the middle, the content is gone. `Stats::targetsLost` counts targets that were drawn on again afterwards, and a message says it once.
* Uploads and compute work go before the pass. `updateBuffer` of a buffer the list has not used yet runs before the list by itself; `mapDiscard` and `allocTransient` never end a pass.
* `Stats::renderPasses`, `targetLoads` and `targetStores`, before and after a frame, are the numbers to bring down.
* Between two submitted lists there is a full barrier: few long lists are better than many short ones.

A layer that carries out Direct3D 11 calls knows little ahead: `ClearRenderTargetView` and `DiscardView` before the first draw become load actions by themselves; what is not stored has to come from
knowledge of the frame (the next use of the texture is a clear, or a resolve is the only use), for example learnt in the frame before.

### Phones: limits, and what to do instead

Vulkan 1.1 is required and nothing else; every extension is optional and has a stand-in. `createShader` and `createInputLayout` refuse what the device cannot do, with the reason.

| | Smallest that Vulkan allows | In the caps | When it is not enough |
|---|---|---|---|
| textures one shader uses | 16 | `maxTexturesPerStage` | refused today. In the renderer, without a change for the caller: descriptor indexing (`VK_EXT_descriptor_indexing`), whose "update after bind" sets have limits of their own, 500,000 and more. To be built when a phone that matters needs it. In the layer: textures of one size and format as layers of an array |
| samplers | 16 | `maxSamplersPerStage` | Direct3D 11 has 16 |
| constant buffers | 12 of 16 KB | `maxConstantBuffersPerStage`, `maxConstantBufferSize` | `BindingType::ConstantStorage`: a storage buffer block, bound with the same `setConstantBuffer`. For the large ones or the ones over twelve |
| storage buffers | 4 | `maxStorageBuffersPerStage` | several buffers in one with offsets among the constants; read-only ones as `TexelBuffer`, which counts as a texture |
| all resources | 128 | `maxResourcesPerStage` | |
| descriptor sets | 4 | `maxDescriptorSets` | the renderer uses 3 |
| colour targets | 4 | `maxColorTargets` | two passes, each with half of the targets (the pixel shader runs twice) |
| vertex streams, attributes | 16, 16 | `maxVertexStreams`, `maxVertexElements` | 16 streams always fit. More attributes: the vertex shader reads the vertices itself from a `RawBuffer` with `gl_VertexIndex` |
| geometry shader | none | `Feature::GeometryShader` | instances and `LayerFromVertex` for layers; points into quads by `gl_VertexIndex`; the rest in a compute shader |
| dual source blending | none | `Feature::DualSourceBlend` | two draws, or blending in the shader with a copy of the target |
| a blend state per target | none | `Feature::IndependentBlend` | the first one counts for all; a target the shader has no output for is undefined where it draws, so leave such targets out |
| border colours | three fixed ones | `Feature::CustomBorderColor` | the nearest is taken; exact: `Clamp` and a comparison in the shader |
| BC formats | none | `Feature::TextureBc`, `isFormatSupported` | decode to RGBA8 or make ASTC / ETC2 on the CPU when the texture is loaded (bimg reads BC), or in a compute shader |
| storage in the vertex stage | read only | `Feature::VertexStorage` | `RawBuffer` and `ConstantStorage` work everywhere: the renderer marks them as only read |

Memory pages: nothing here assumes 4 KB. The Android libraries are built with segments aligned to 16 KB (NDK r28's default; looked at in a linked test program). Buffers and copies follow the
device's own alignments. No code is for x86 or Windows only, and there are no loops over pixels or vertices on the CPU apart from filling a buffer with one value.

### What a caller has to know

* **Limits.** `getCaps()` gives those of the device: see the table above.
* **Threads.** The top of the header says which calls may come from any thread.
* `gl_VertexIndex` and `gl_InstanceIndex` include the base, Direct3D's `SV_VertexID` and `SV_InstanceID` do not.
* A constant buffer range that is smaller than the block the shader declares reads as zero past its end only with `Options::robustBuffers`.
* Textures and typed buffers whose component type is not the shader's (`Binding::numeric`) read as an empty slot.
* A texture view that shares levels or layers with something the same draw or dispatch writes reads as an empty slot, as in Direct3D 11. `setReadWhileWritten(list, true)` lets
  compute shaders read it, as consoles do: a shader can make each level of a texture from the one before through a view of all of them. Textures that are bound as storage stay in
  `VK_IMAGE_LAYOUT_GENERAL` for those dispatches, in every part that is read. Texels that one dispatch both reads and writes are the caller's to order (tested: `read_while_written` in
  `test_sync`, with the validation layer's synchronization checks).
* Up to 4 constant buffers of a vertex, pixel or compute shader have dynamic offsets, and a recording uses descriptor sets with the same content again. Draws that differ in where
  their constants are cost no set: many small ranges of one buffer (`allocTransient`) are cheaper than many buffers (tested: `sets_are_used_again` in `test_binding`).
* An empty slot gives zero, except for multisampled textures on a GPU without null descriptors, where the content of the stand-in is not defined.
* `resolve` with an sRGB format averages as light or the stored numbers, as the driver likes (AMD's on Windows: the numbers). A pixel shader that reads the samples is exact. Depth cannot be resolved.
* `generateMips` filters in the texture's own format: a texture with `OtherFormats` that is viewed as sRGB is filtered as plain numbers. Not for compressed formats.
* Depth-stencil textures take no first contents (`TextureDesc::data`); copy each part with `copyBufferToTexture`.
* A pipeline is built at the first draw that needs it, which can take milliseconds. There is no way yet to build one ahead or to keep the driver's cache on disk.

### What a draw costs

Recording, on one CPU thread of the development machine, Release build, median of 15 lists of 5,000 draws: about 0.6 microseconds with new constants, 1.3 with new constants for two stages and
another texture, 2.9 when one of the 42 resources of a pixel shader changes (all 42 are looked at and written again; that is the first thing to improve if a game asks for it).

### Where it is

`bgfx/src/nue_d3d_vk*.{h,cpp}`: `_host.h` is all that the renderer sees; `_device` (attach, memory, submits), `_format`, `_resource`, `_spirv` (reads the module and puts its bindings where
they belong), `_pipeline`, `_list` (state), `_hazard` (barriers and passes), `_draw`, `_copy`, `_query`. `nue_d3d_stub.cpp` answers in builds without Vulkan. In `renderer_vk.cpp` and
`video_vk.cpp` only calls were added, marked `NUE-PATCH:vk-d3d-*`: a lock around the shared queue, more device features and extensions, attach and detach, the validation messages.
