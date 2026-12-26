# Third-party code used by the graphics module (`nue_gfx`)

Rule: nothing here is copied into the repository tree except where a row says "copied". Everything else is a pinned git submodule (read-only for us) and keeps
its own licence files. The user reviews licences afterwards; this file is the list. Dates are the day the row was written (2026-10-25).

bgfx, bx, bimg and bgfx.cmake come together in NUE's own repository nue-bgfx, with the complete history, licences and third-party folders of the originals (`docs/NUE_BGFX.md`).
Its pinned commit is the one of the submodule; the commits below are those of the originals it is based on.

## Linked into `libnue` when `-DNUE_WITH_GFX=ON`

| Component | Where | URL | Pinned commit | Licence | What we use | Changes |
|---|---|---|---|---|---|---|
| bgfx.cmake (CMake wrapper) | `third_party/nue_bgfx` | https://github.com/bkaradzic/bgfx.cmake | `bde764cb5c705241fb9cb1bab22cc9e7327e61cb` | CC0 1.0 (`LICENSE`) | `add_subdirectory`: builds the three libraries below | none (we set cache variables: handle limits, no tools, no examples, no WebGPU/video) |
| bgfx | `third_party/nue_bgfx/bgfx` | https://github.com/bkaradzic/bgfx | `7a22023ed4c092bc51bede4d9ca9536dba45eef3` (API 178) | BSD-2-Clause (`bgfx/LICENSE`) | the renderer: Direct3D 11/12, Vulkan, Metal, OpenGL, OpenGL ES, Noop | **changed**: NUE's commits in nue-bgfx (native passes, native textures, Vulkan extensions and performance, `<bgfx/nue_d3d.h>`), `docs/GFX.md`, `nue/docs/GUIDE.md` there |
| bx | `third_party/nue_bgfx/bx` | https://github.com/bkaradzic/bx | `c2be5e0797dcca980bbaa9cd78ad55b643108f6f` | BSD-2-Clause (`bx/LICENSE`) | base library of bgfx (allocators, strings, math, threads) | none |
| bimg | `third_party/nue_bgfx/bimg` | https://github.com/bkaradzic/bimg | `a5c0eb2f4fbbdc65f9e985231c6c2b5329cebf39` | BSD-2-Clause (`bimg/LICENSE`) | image/texture format tables and the decoders bgfx uses for formats a GPU cannot sample | **built without its ASTC decoder** (`BIMG_CONFIG_DECODE_ASTC=0`, its bundled astc-encoder sources removed from the target in `cmake/NueGfx.cmake`): `src/texture` links the current astc-encoder (5.7.0) into the same library and two copies of the same global symbols cannot coexist |
| SDL3 | `third_party/SDL` | https://github.com/libsdl-org/SDL | `829a65d769d935c4852f8159e964312c0957260a` | zlib | window handles (already a dependency of the engine, not new) | none |

Header-only third-party code that comes with bgfx and is compiled into bgfx (not separate libraries): `bgfx/3rdparty/directx-headers` (MIT, Microsoft),
`bgfx/3rdparty/khronos` (EGL/GLES/GL/Vulkan headers, Apache-2.0 OR MIT), `bgfx/3rdparty/renderdoc/renderdoc_app.h` (MIT). Each keeps its licence header or
`LICENSE` file inside the submodule. The bgfx tools (shaderc, texturec, geometryc) are not built (`BGFX_BUILD_TOOLS=OFF`), so glslang, spirv-tools, spirv-cross,
dear-imgui, meshoptimizer, etc. are not compiled into anything.

## Used by the sample and the local test (referenced in place, not copied)

| File | Path in the submodule | Licence | Use |
|---|---|---|---|
| `vs_ocornut_imgui.bin.h`, `fs_ocornut_imgui.bin.h`; for `tests/gfx/gpu/test_draw_state.cpp` also `vs_imgui_image.bin.h`, `fs_imgui_image.bin.h` | `third_party/nue_bgfx/bgfx/examples/common/imgui/` | BSD-2-Clause (bgfx) | pre-compiled vertex + fragment shader (binaries for DXBC, DXIL, SPIR-V, Metal, GLSL, ESSL, WGSL): `samples/hello_gfx/draw.hpp` includes them from the submodule, so `hello_gfx` needs no shader compiler and runs on every renderer. The shader sources (`.sc`) next to them document what the binaries do. |

## Ideas taken from, not code copied

* bgfx's own `examples/common/entry` (SDL window glue): the way a native handle goes into `bgfx::Init::swapChain.nwh/ndt` and `platformData.type` (Wayland) is the same
  as there; the code in `src/gfx/gfx_bgfx.cpp` is written for this engine.
* bgfx's `CallbackI` stub (`bgfx/src/...`) as the template for the callback class (log, fatal, cache, screenshot).

## Not used (evaluated)

* `bgfx::createEmbeddedShader` tables other than the imgui pair, nanovg shaders: not needed.
* `bimg_encode` / `bimg_decode` (stb, libsquish, nvtt, tinyexr, lodepng): not linked; image work belongs to `nue_texture`.
