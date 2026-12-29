# The renderer over NUE's bgfx

`create_bgfx_device`: a `raster::Device` ([../README.md](../README.md)) on the submodule `third_party/nue_bgfx`. A module apart, `nue_legacy_raster_bgfx` with the option `NUE_WITH_LEGACY_RASTER_BGFX`, so that the
consoles build and are tested without a renderer. It draws with Vulkan, Direct3D 11 and 12, OpenGL, OpenGL ES and Metal, and with none of them, for tests of what comes before the graphics card.

```cpp
#include "nue_legacy/raster/bgfx/device.hpp"

raster::BgfxOptions options;
options.window = hwnd;                    // or an X11 window, a wl_surface, an ANativeWindow, a CAMetalLayer
options.width = 1280, options.height = 720;
std::unique_ptr<raster::Device> device = raster::create_bgfx_device(options);        // null, with a line in the log, when nothing starts
...
raster::resize_bgfx_device(*device, width, height);
```

Inside an engine that has started bgfx itself: `external_init = true`, `first_view` and `view_limit` for the views that are the device's, and `submit_frame` for whoever calls `bgfx::frame`. The device may still send a
frame off without showing it (`BGFX_FRAME_FLUSH`), when a layer reads pixels back or something runs out: draw the engine's own things after the console's `present`.

## How it works

| Folder | What |
|---|---|
| `spirv/` | `PixelProgram` to a SPIR-V module (`pixel`), the one vertex stage (`vertex`), the writer of both, the places of what they read (`bindings.hpp`), and a structural check that the tests use |
| `shader/` | the module for the renderers that read something else: `cross` (SPIRV-Cross: HLSL, GLSL 4.3, GLSL ES 3.1, MSL), `compile_d3d` (HLSL to byte code, with the compiler that is part of Windows), `container` (the file format of bgfx's shader compiler, so that bgfx takes it) |
| `device/` | `frame` (bgfx itself, and views in order), `programs`, `textures`, `formats`, `state`, `geometry`, `own_programs` (copies, depth words and presenting, written as pixel programs), and the device: `bgfx_device`, `draw`, `update`, `copy`, `depth_words` |

A program is one uniform block (its constants, the size of each texture that `fetch` reads, a bias), textures and samplers at fixed places, and immediates as constants. Whole numbers are rounded, cut to 32 bits, and
changed back. `discard` takes effect at the end, so that textures read after it still have their neighbours. The viewport is a scale and a shift in the vertex stage, and bgfx's own is always the whole target: a pass
whose draws have a hundred viewports stays one view.

bgfx draws a frame as a list of views, each with one target, and in each the copies come before the draws. The device begins a new view when the target changes, when a pass clears, and when something has to be copied
after a draw. When views, draws, copies or memory for vertices run out, the frame goes off without being shown and another begins. A texture that nothing in the frame has touched is filled at once; one that has been
used is filled by way of another texture and a copy, so that earlier draws see what was there.

## State

| | |
|---|---|
| Implemented | everything in `device.hpp`: the five colour formats and depth with stencil, all operations, samplers, factors, tests, topologies; copies of every kind, also of parts of a depth buffer; depth and stencil as words, in and out; `target()`; presenting with the picture's shape and black bars |
| Accepted and ignored | `Load::discard`: what was there stays |
| Refused, with one line in the log for each kind | what the CPU device refuses. Constants and textures that are not given are zeros |
| Another format than asked for | `rgb5a1` is kept as rgba8, `r16` as r32f, `rgba16f` as rgba32f, `depth` as a 32-bit float with stencil, where a renderer cannot draw to the first. The bytes of a layer stay the same, and the log says it. The depth also where 24 bits do not come back as they went in, which the device tries out with 256 words when it starts |
| Missing | nothing of the interface |

Where it differs from the CPU device, and why:

| | |
|---|---|
| `Caps::read_target` | false unless `BgfxOptions::read_target` asks for it. No renderer of bgfx lets a program read the target, so the device copies the part that a draw touches, before each such draw. It works everywhere, but a layer that can put many draws behind one copy is faster when it does that itself |
| Blend constant | in 8 bits, because bgfx has it so. The constants of the consoles have 8 bits |
| Colours | one step of 8 bits: what is between the corners, and the weights of filters, are the graphics card's. After blending two, in a pixel here and there, where a renderer blends with 8 bits and rounds the colour, the factors and the products each (Mesa's CPU renderer) |
| Depth kept as a float | comparisons are finer than 24 bits: two depths that share a word of 24 bits are not equal |
| Levels of detail | the graphics card's formula, within what Vulkan and Direct3D allow |
| `min` and `max` below the smallest normal number, `log2`, `exp2` | the graphics card's |
| Lines | the diamond rule on Direct3D; Vulkan and OpenGL allow a pixel more or less at the ends of lines that are not straight |
| A texture that the pass draws to | reads as it was before the draw, level 0 only (the CPU device: as it is at each pixel) |

`depth.bias` is added in the vertex stage when every corner stays inside the range of depths, and otherwise in a second form of the program that writes the depth itself, which is slower.

## Tests

`tests/legacy/raster/bgfx/`. The first three need no graphics card.

| Test (`nue_test_legacy_raster_bgfx_`) | What it checks, and against what |
|---|---|
| `spirv` | the numbers of the writer against Khronos' header; every program of the tests, one for each operation, the device's own ones, the smallest and the largest: each module passes the structural check, and SPIRV-Cross translates it to HLSL, GLSL, GLSL ES and MSL; the check refuses fifteen kinds of broken module; places and names as bgfx looks for them |
| `container` | read back by a reader that follows bgfx's own; on Windows Microsoft's compiler takes the HLSL of every program |
| `state` | states against bgfx's names; places by following a corner by hand; formats against their definition, with all 65536 numbers of 16 bits; the whole device over the renderer that draws nothing: refusals, and thousands of calls with so few views, programs and textures that it has to send frames off |
| `scenes` | the scenes of the CPU device's tests, and a picture for each operation: the pixels of the CPU device, one step apart at most (two in the scene that says so). Again with four views, sixteen programs, and bgfx on the same thread |
| `draws` | blending with every factor and operation, in 8 bits and in halves; every comparison and stencil operation, with the words of the depth buffer afterwards; bias; culling, viewports, scissors, clipping; samplers; points; what is left out |
| `textures` | every format in and out, drawn to, cleared, copied to every other; depth words; textures that change between the draws of one frame |
| `engine` | `external_init`: the scenes in a bgfx that the test has started; the test's own view, its frames, and what is in use of bgfx before and after |

The last four run on every renderer of bgfx that starts on the machine, and report themselves as skipped where none does. `NUE_RASTER_RENDERER=vulkan` tries only that one, and `on_vulkan`, `on_opengl`, `on_d3d11`,
`on_d3d12` and `on_metal` in the list of tests are the scenes with one each, so that it shows which ones start. They have no window: presenting to one is not tested.

| Renderer | Where it has drawn the pictures of the tests |
|---|---|
| Vulkan, OpenGL | Linux x64 in CI, with Mesa, which draws on the CPU. Vulkan's 24 bits of depth do not come back exactly there, so that this is also the test of a depth buffer kept as a float |
| Direct3D 11, Direct3D 12 | Windows x64 in CI, on a machine without a graphics card |
| OpenGL ES, Metal | nowhere. The programs are translated for them and nothing has compiled the result |

No graphics card, no arm64 and no phone has run it yet.

## Asked of gfx

What bgfx does not have, and what the device does instead. Nothing here is wrong without it; it would be faster or shorter.

| | Instead |
|---|---|
| Reading the target in a pixel program (input attachment, framebuffer fetch, a rasterizer ordered view) | a copy of what the draw touches, before each draw that reads it. The PlayStation 2 does this often. With it `Caps::read_target` would be true by itself |
| Copying a part of a depth buffer, and reading one back | nine draws to a colour texture and nine back (`device/depth_words.cpp`): the depth in one, the stencil bit by bit with the stencil test |
| A stencil value from the pixel program (`SV_StencilRef`, `VK_EXT_shader_stencil_export`) | eight of those nine draws |
| `rgb5a1` with red in the low bits, as a texture that is drawn to (Vulkan has `A1B5G5R5` since maintenance5) | red and blue change places on the CPU, in and out |
| A blend constant of four floats | 8 bits for each |
| `bgfx::setStencil` with a write mask in its words: it is the read mask of the back word, which is written nowhere but in the renderers | used as it is |

## Origin

The code is written for NUE. The file format of the containers and the meaning of its numbers were read in bgfx (BSD-2-Clause), in the submodule. SPIRV-Cross (Khronos, Apache-2.0) is built from the submodule, where bgfx
carries it (`bgfx/3rdparty/spirv-cross`); nothing of it is copied here. The numbers of SPIR-V are those of its specification. On Windows `d3dcompiler_47.dll`, a part of the system, is opened when Direct3D is used.
