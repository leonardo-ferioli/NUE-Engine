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
mini_video (see its folder), renderdoc_app.h (MIT), spirv-cross (Apache-2.0 OR MIT; used by `src/legacy/d3d9`); in `bimg/3rdparty` astc-encoder (Apache-2.0).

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

`bgfx::nue::d3d` is a second way to use the device bgfx opened, for `legacy_d3d11x`. The header is the reference; this is the idea.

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
