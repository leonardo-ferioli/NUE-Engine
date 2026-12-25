# legacy_d3d11x: the Direct3D 11.X layer

`legacy_d3d11x` answers the calls of Direct3D 11.X, the Xbox One variant of Direct3D 11, for statically recompiled games, and carries them out with NUE's own
bgfx. It follows the shape of [LEGACY_LAYERS.md](LEGACY_LAYERS.md). It knows no game, no guest pointer and no Windows type.

> **State.** First stage. Level A, the shader translator and the renderer adapter work: the drawing tests and real game shaders give the pictures of the PC's
> Direct3D 11 on the same GPU (AMD, Windows, Vulkan). **No game has run on it yet.** Missing: the COM facade, memory the game places itself, tiled layouts, a
> window. The library compiles for Android ARM64 without the adapter; nothing has run on a phone, on Linux or on another GPU.

## Structure

```
 recompiled game
   |  D3D11.X objects                       facade: not written yet; thin, apart from the library, over the bridge of legacy_xone
 Level A   Device, Context                  include/nue_legacy/d3d11x/{device,context}.hpp       handles and spans
   |       immediate, recorded lists        src/legacy/d3d11x/device/
   |       DXBC -> SPIR-V                   src/legacy/d3d11x/{dxbc,spirv}/                      no dependency
 Level B   Gpu                              include/nue_legacy/d3d11x/gpu.hpp
   |-- NullGpu                              src/legacy/d3d11x/null/     hashes every call, no window or GPU
   `-- BgfxGpu                              src/legacy/d3d11x/bgfx/     over <bgfx/nue_d3d.h>
```

| Target | What it is |
|---|---|
| `nue::legacy_d3d11x` | everything but the output; `-DNUE_WITH_LEGACY_D3D11X=ON` |
| `nue::legacy_d3d11x_bgfx` | the output. Exists when the bgfx of the build has `bgfx/nue_d3d.h`: `-DNUE_BGFX_FORK=ON`, or `-DNUE_BGFX_CMAKE_DIR=<folder>` |

There is no ABI promise for these headers.

## Decision: NUE's own bgfx, extended

Can Direct3D 11 calls of this kind go through bgfx? The numbers come from the 6,115 different shaders of one large game:

| What the shaders need | Stock bgfx | Seen |
|---|---|---|
| textures and buffers read by one stage | 16, shared with samplers | up to 36; 1,157 of 2,484 pixel shaders in the sample need more than 16 |
| register numbers | 0 to 15 | up to t116 |
| samplers apart from textures | no | up to 10 for 36 textures; 1,537 shaders use comparison samplers |
| constant buffers | named uniforms | up to 9 in a shader, 32 KB each, indexed at run time in most vertex shaders |
| shaders made at run time from SPIR-V | its own container | all of them |
| command lists recorded on several threads | encoders of one frame | the console way of drawing |

It does not fit, and squeezing it in would mean repacking every shader and texture binding on every draw. Native passes beside bgfx would work, but then a second
renderer has to be kept in step with the first on every platform. The choice: NUE keeps **its own fork of bgfx** (`third_party/nue_bgfx`, see `docs/NUE_BGFX.md`
of that branch) with an interface for this kind of work, `bgfx::nue::d3d`: sparse slots per stage, constant buffers with offsets, separate samplers, SPIR-V, command
lists, fences. This layer calls only that interface. It has no Vulkan or Direct3D code, and making draws cheaper is the business of the fork.

## The console's interface

Learned from public documentation and from the calls in game code; the confidence says how good the evidence is.

* **Contexts carry their function table inside the object**: slot *n* is at `context + 0x3d0 + 8 * n` and is called with the context in rcx. Only `IUnknown` and
  `GetDevice` go through the pointer at offset 0. The device, resources, views and DMA contexts are ordinary COM objects. (high)
* `ID3D11DeviceChild` has one method more than on the PC, so the first context methods sit one slot later. Topology is set by inline code, so from
  `VSSetShaderResources` (25) on the numbers are those of the PC again. (high)
* **Inline code writes into the context**: the topology at `+0x170` (the dword at `+0x174`, shifted right by 9, is the primitive type of the GPU: 1 points, 4 triangles,
  6 strip), and, depending on the flags in the byte at `+0x390`, shaders and resources as GPU packets. With that byte at 3, inline code calls functions
  (`SetFastResources`, `PSSetShader` ...) instead. The facade sets it to 3 and reads the topology at every draw. (high)

| Slots | Method | Confidence |
|---|---|---|
| 8 to 24 | VSSetConstantBuffers, PSSetShaderResources, PSSetShader, PSSetSamplers, VSSetShader, DrawIndexed, Draw, Map, Unmap, PSSetConstantBuffers, IASetInputLayout, IASetVertexBuffers, IASetIndexBuffer, DrawIndexedInstanced, DrawInstanced, GSSetConstantBuffers, GSSetShader | high |
| 25 and up | as on the PC | high |
| 13 DrawIndexed, 21 DrawIndexedInstanced | arguments are packed in pairs: `count << 32 \| first`, and for 21 `first instance << 32 \| base vertex` | high; upper half of the last: medium |
| 20 IASetIndexBuffer | (size flag: 0 = 16 bit, 1 = 32 bit; buffer; offset) | high |
| 151, 152 | FlushGpuCaches, FlushGpuCacheRange | medium |
| 153, 154, 155 | InsertWaitUntilIdle, InsertFence, InsertWaitOnFence | medium-high, high, high |
| 156, 157 | RemapConstantBufferInheritance, RemapShaderResourceInheritance | medium-high |
| 196, 197 | automatic cache flushing on or off, WriteEvent | medium, high |
| 198, 199 | Suspend, Resume | high |
| 208 | room in the inline command buffer | high |
| 209 | SetFastResources: a table of 20-byte entries `{u32 op; u64 object; u64 extra}`, `op = kind << 24 \| stage << 16 \| slot << 8 \| 1`; kind 0x80 resource, 0x90 constant buffer, 0xa0 sampler, 0x91 vertex buffer (`extra` = stride << 48) | high |
| 214 | write a value at the end of the pipe | medium-high |
| 222, 223, 240 | not known: a mask, (memory, float), a barrier | low |
| Device | PC methods in PC slots, seen for 3 to 13, 15, 18, 20 to 24 and 27; GetImmediateContext is 41, one later than on the PC | high |
| DeviceX 59 to 65, 67 | CreateDmaEngineContext, IsFencePending, IsResourcePending, CreatePlacementBuffer, CreatePlacementTexture1D, 2D, 3D, CreateSamplerStateX (raw GPU sampler) | high; 67 medium-high |
| DMA context 9, 16 to 19, 22, 24 | CopyResource, InsertFence, InsertWaitOnFence, Submit, last error, FillMemoryWithValue, LZDecompress | 18, 19 medium; 24 medium-high; others high |
| Free functions | D3D11XCreateDeviceX, DXGIXPresentArray, D3DMapEsramMemory, XGComputeOptimalTileMode, XGComputeOptimalDepthStencilTileModes, XGComputeTexture2DLayout / 3DLayout, XGCreateTexture1D/2D/3DComputer | high (imports) |

## Coverage

Done: works and is compared with Direct3D 11, unless the note says otherwise.

| Area | State |
|---|---|
| Buffers, 1D / 2D / 3D / cube / array / multisampled textures, all views | done |
| Dynamic, staging, UpdateSubresource, copies, CopyStructureCount, resolve, GenerateMips | done |
| Vertex, pixel, geometry and compute shaders of model 4 and 5 | done; see the limits below |
| Blend, depth, stencil, raster state, scissors, 8 targets, storage views with hidden counters | done; wireframe and line drawing not compared |
| Draw, DrawIndexed, instanced, indirect; Dispatch, indirect | done |
| Constant buffers with offsets | done |
| Deferred contexts, lists, inherited bindings | done |
| Clears of targets, depth, storage | done |
| Queries: occlusion, predicate, timestamp, event | done; pipeline statistics give zeros |
| Fences, write at end of pipe | done; each one submits the work recorded so far |
| Present | a callback with the texture; no window has been tried |
| Cache flushes, WaitUntilIdle, WriteEvent, Suspend, Resume, automatic flushing | accepted, counted and ignored: the renderer does its own synchronisation |
| Resources in memory of the game (CreatePlacement*) | missing: `create_placed` exists in the interface, the adapter refuses it |
| `XG*` layouts and tiling, ESRAM, raw GPU samplers | missing. ESRAM will be ordinary memory |
| DMA contexts, LZDecompress | missing |
| COM facade, SetFastResources, inline topology | missing |
| Hull and domain shaders | missing (none in the shaders examined) |

## Shaders

DXBC is read and SPIR-V 1.3 written by this layer, without a library. Opaque custom-data blocks, which the console's compiler adds, are skipped. Every
Direct3D register number is kept: locations are registers, and a table says which slot each descriptor is.

Not translated (creation fails with a message): `sample_pos` and `sample_info` of the rasteriser, geometry streams other than 0, instanced geometry shaders,
arrays of registers in geometry inputs, doubles, hull and domain shaders.

## Known differences

* `discard` ends the invocation (OpKill) unless the device can demote it, so derivatives after it can differ at the edge.
* A float outside the integer range gives an undefined integer; Direct3D saturates.
* SV_VertexID and SV_InstanceID include the base values unless the device has draw parameters; Direct3D starts at 0.
* Reading past the end of a buffer gives zero only with `Options::robustBuffers` of the renderer, which the host sets before `bgfx::init`.
* A pixel shader input that the stage before does not write is undefined.
* D24S8 becomes D32S8 on GPUs without it (AMD on Vulkan). Copies of such depth to a staging texture give floats.
* `Map(Write)` without discard on memory the CPU does not see loses what the game does not write.
* Views of raw buffers must start at the storage alignment of the device (often 16 bytes, up to 256 on phones).

## Phones

ARM64 is the first target. Where the game asks for more than phones promise:

| Asked | Phones | What happens |
|---|---|---|
| up to 36 resources in a stage | Vulkan guarantees 16; current GPUs give far more | a shader over `GpuCaps::max_stage_resources` is reported in the log and left to the renderer to accept or refuse; no fallback written yet |
| constant buffers of 32 KB | 16 KB guaranteed, 64 KB common | constant buffers larger than the device shows at once are read as storage buffers. `BgfxGpuDesc::max_uniform_range` lowers the limit by hand |
| BC textures | Adreno has some, Mali none | refused with a message; they have to be converted first (ASTC, `nue_texture`) |
| geometry shaders | often missing | refused with a message; no fallback yet |
| D24S8 | varies | D32S8 |

The CPU code uses no x86 instructions and nothing that depends on the size of a page.

## Tests

```
cmake --preset windows-x64 -B build/d3d11x -DNUE_WITH_LEGACY_D3D11X=ON
cmake --build build/d3d11x -j 4
ctest --test-dir build/d3d11x -R legacy_d3d11x
```

| Test | What it does |
|---|---|
| `format`, `shaders`, `context`, `lists`, `objects` | no GPU: null adapter and translator, with shaders of our own (`shaders/*.hlsl`, compiled into `fixtures.inc` by `make_fixtures.py`) |
| `draw` | Windows: the same Level A calls on the PC's Direct3D 11 and on NUE's bgfx, images compared. Without the fork it compares the driver with WARP, which checks the drawings |
| `game_shaders` | translates every shader of a pack; skipped without one |
| `game_draw` | Windows: runs the shaders of a pack with made-up inputs on both. Every shader is tried on WARP first, so one that does not end never reaches the GPU, and WARP has the casting vote when the driver of Direct3D 11 and NUE do not agree: under load that driver sometimes draws half the points of one shader |

A pack is a file the user makes from their own copy of a game: repeated `{u32 size, 12 bytes of name, DXBC}`. `NUE_D3D11X_SHADER_PACK` names it and
`NUE_D3D11X_SHADER_STEP` takes every n-th shader. Packs never enter the repository. `NUE_D3D11X_VALIDATION=1` turns on the Vulkan validation layer where it is
installed (`VK_ADD_LAYER_PATH`); its errors fail the test. `NUE_D3D11X_MINIMUM=1` keeps the renderer to the least
Vulkan allows a device to have and `NUE_D3D11X_UNIFORM_RANGE=16` reads every constant buffer as a storage buffer. `NUE_D3D11X_DUMP`, `NUE_D3D11X_REFERENCE=warp` and `NUE_D3D11X_GAME_ONLY` help to look at one case.

Results on 2026-12-25 (AMD integrated GPU, Windows 11, no validation errors):

* `draw`: 12 drawings, every image equal to Direct3D 11 (at most one step of 1/255 at the edges of a blend, a filter or a resolve).
* 6,115 shaders of a game: 6,114 translated, and SPIRV-Tools finds all of them valid. The other one uses `sample_pos`.
* `game_draw`: 111 pixel shaders, 248 vertex shaders and 10 vertex and pixel shader pairs that fit each other, a sample over the whole pack: no value more than
  1/255 away. 15 pixel shaders and 11 pairs were left out because WARP does not finish them with made-up inputs, 4 because they write neither colour nor depth.
* The same with every constant buffer read as a storage buffer: 12 drawings, 64 pixel shaders, 118 vertex shaders and 9 pairs, all equal (one vertex shader by WARP's vote).
* With the least Vulkan allows a device to have (`NUE_D3D11X_MINIMUM=1`): what fits is equal; 27 of 64 pixel shaders and 1 of 118 vertex shaders are refused with a message,
  for their textures or storage buffers.

Not covered by these: compute and geometry shaders of a game (translated, not run), speed, long runs.
