# legacy_xbox_gfx: the graphics chip NV2A

A model of the chip, over the renderer interface of Direct3D 11.X (`nue::d3d11x::Gpu`). The console's Direct3D 8 is part of the game: what arrives here are registers and
the pushbuffer. Option `NUE_WITH_LEGACY_XBOX_GFX`, target `nue::legacy_xbox_gfx`; it needs neither the bridge nor the kernel.

| Folder | |
|---|---|
| `device/` | registers, interrupts, instance memory, display |
| `fifo/` | the pushbuffer: pusher, puller, objects |
| `kelvin/` | the 3D class: `methods.hpp` (numbers), `state.hpp` (what it remembers; batches; `Renderer`) |
| `vertex/`, `fragment/` | shaders made from vertex programs, fixed function, texture stages and register combiners |
| `texture/`, `surface/`, `draw/` | textures, targets in guest memory, draws |
| `spirv/` | the writer of shader modules |
| `third_party/nv2a_vsh_cpu/` | an interpreter of vertex programs: what the translator is compared with |

`interface.hpp` says how the parts meet. The functions it declares have bodies that do nothing until their part is written. `texture/swizzle.hpp` (Morton order, both ways)
is written and tested.

## Coverage

Missing: everything but the contracts and the swizzled layouts.

## Tests

`contract`: the state's views, the shader writer, the vertex program interpreter, and that every function of `interface.hpp` is there. `texture_swizzle`: known positions, there
and back. `vertex_eval`: the interpreter of generated shaders that the other tests use (`tests/legacy/xbox/gfx/spirv_eval.hpp`). Shaders that a test writes as `.spv` files into
the folder of `NUE_XBOX_SPIRV_DIR` are checked by `spirv-val` in CI.
