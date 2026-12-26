# legacy_d3d11x: the Direct3D 11.X layer

`legacy_d3d11x` answers the calls of Direct3D 11.X, the Xbox One variant of Direct3D 11, for statically recompiled games, and carries them out with NUE's own
bgfx. It follows the shape of [LEGACY_LAYERS.md](LEGACY_LAYERS.md). It knows no game, no guest pointer and no Windows type.

> **State.** Level A, the shader translator and the renderer adapter work: the drawing tests and real game shaders give the pictures of the PC's Direct3D 11 on the
> same GPU (AMD, Windows, Vulkan). The console's interface, memory the game places itself, tiled layouts and the window are written and tested with programs of our
> own. The first game gets as far as its first scene that can be driven; **no game has been played from start to end with it yet.** Everything compiles for Android ARM64; nothing has run on a phone, on Linux or on another GPU.

## Structure

```
 recompiled game
   |  d3d11_x.dll, xg_x.dll                 include/nue_legacy/d3d11x/xone.hpp, src/legacy/d3d11x/xone/      thin, over the bridge of legacy_xone
 Level A   Device, Context                  include/nue_legacy/d3d11x/{device,context}.hpp       handles and spans
   |       immediate, recorded lists        src/legacy/d3d11x/device/
   |       DXBC -> SPIR-V                   src/legacy/d3d11x/{dxbc,spirv}/                      no dependency
   |       tiled layouts                    src/legacy/d3d11x/tiling/
 Level B   Gpu                              include/nue_legacy/d3d11x/gpu.hpp
   |-- PlacedGpu                            src/legacy/d3d11x/placed/   resources in memory the game chose, over any other Gpu
   |-- NullGpu                              src/legacy/d3d11x/null/     hashes every call, no window or GPU
   `-- BgfxGpu                              src/legacy/d3d11x/bgfx/     over <bgfx/nue_d3d.h>
```

| Target | What it is |
|---|---|
| `nue::legacy_d3d11x` | everything but the output; `-DNUE_WITH_LEGACY_D3D11X=ON` |
| `nue::legacy_d3d11x_bgfx` | the output. Needs the submodule `third_party/nue_bgfx` (`git submodule update --init --depth 1 third_party/nue_bgfx`), or a checkout of nue-bgfx given with `-DNUE_BGFX_CMAKE_DIR=<folder>`; without either it is left out |
| `nue::legacy_d3d11x_xone` | the console's interface. Exists when `legacy_xone` is built too (`-DNUE_WITH_LEGACY_XONE=ON`) |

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
renderer has to be kept in step with the first on every platform. The choice: NUE keeps **its own fork of bgfx** (the repository nue-bgfx, see [NUE_BGFX.md](NUE_BGFX.md))
with an interface for this kind of work, `bgfx::nue::d3d`: sparse slots per stage, constant buffers with offsets, separate samplers, SPIR-V, command
lists, fences. This layer calls only that interface. It has no Vulkan or Direct3D code, and making draws cheaper is the business of the fork.

## A title with a window

The title runs on its own threads (`docs/LEGACY_XONE.md`). The main thread has the window and bgfx, and shows each picture when the title presents it:

```cpp
#include "nue_legacy/d3d11x/bgfx_screen.hpp"
#include "nue_legacy/d3d11x/xone.hpp"

// window: a nue_window. bgfx must be on Vulkan and render on the thread that calls it
nue::d3d11x::prepare_bgfx();
nue_gfx_desc g; NUE_STRUCT_INIT(&g);
g.window = window; g.renderer = NUE_RENDERER_VULKAN; g.flags = NUE_GFX_VSYNC | NUE_GFX_SINGLE_THREADED;
nue_gfx_create(&g, &gfx);
nue_gfx_set_auto_events(gfx, NUE_TRUE);                                  // follows the window's size

std::string why;
auto screen = nue::d3d11x::BgfxScreen::create([] { nue_gfx_present(gfx, nullptr); }, &why);
auto gpu = nue::d3d11x::create_bgfx_gpu({.present = screen->sink(), .log = log, .read_while_written = true}, &why);     // both null, with the reason in `why`, when the GPU cannot do it

nue::d3d11x::xone::HostDesc host;
host.gpu = gpu.get(); host.probe = probe; host.log = log;
host.hold_memory = nue::legacy::xone::hold_memory;                       // for titles that give memory back while they draw
nue::d3d11x::xone::install(host);                                        // before xone::load_image()
// ... load and start the title ...

while (!xone::wait_title(0, &code)) {
    nue_pump_events();
    int32_t w = 0, h = 0;
    nue_window_get_pixel_size(window, &w, &h);
    screen->show(10, w, h);                                              // waits for a picture, up to 10 ms
}
```

When the title is over: `screen->close()` (a title that waits for the window goes on), stop the title, `xone::uninstall()`, then destroy `gpu`, `screen` and `gfx` in this order.

The picture is copied on the GPU into one of two textures of the screen, so the title does not wait for the display unless it is a whole picture ahead.

Without a window, `NullGpu` in place of `create_bgfx_gpu` lets the title run and draws nothing. The title draws at the size it chose; `show()` fits that into the
window with black bars. Presenting with interval 1 or 2 takes one or two periods of 60 Hz (`HostDesc::refresh`), whatever the renderer and the real screen are.

What is missing stops the title with its name (`ID3D11Device::CheckFormatSupport (slot 29) is not written`). `HostDesc::probe` logs each missing thing once and returns 0,
and gives objects that do nothing for creations that failed: the title never gets a null pointer it did not ask for.

One mutex guards the renderer's work: the immediate context, the DMA contexts and fences may be called from different threads. Recording on deferred contexts and
creating objects take no part in it.

## The console's interface

Learned from public documentation and from the calls in game code; the confidence says how good the evidence is.

* **Contexts carry their function table inside the object**: slot *n* is at `context + 0x3d0 + 8 * n` and is called with the context in rcx. Only `IUnknown` and
  `GetDevice` go through the pointer at offset 0. The device, resources, views and DMA contexts are ordinary COM objects. (high)
* `ID3D11DeviceChild` has one method more than on the PC, so the first context methods sit one slot later. Topology is set by inline code, so from
  `VSSetShaderResources` (25) on the numbers are those of the PC again. (high)
* **Inline code writes into the context**: the topology at `+0x170` (the dword at `+0x174`, shifted right by 9, is the primitive type of the GPU: 1 points, 4 triangles,
  6 strip), and, depending on the flags in the byte at `+0x390`, shaders and resources as GPU packets. With that byte at 3, inline code calls functions
  (`SetFastResources`, `PSSetShader` ...) instead. The facade sets it to 3 and reads the topology at every draw. (high)

* **A list goes on from the state of the context that runs it**, and that context has its own state again afterwards: titles set targets, viewports, states and shared
  resources once and run hundreds of lists that say only what changes. A list that wants default state begins with `ClearState`. (high: without it their pictures are empty)
* **`CreateDeferredContext` with flag `0x20000`** (seen in `0xa0000` and `0x60000`): the targets set in the list are textures of 1 x 1 with the right formats, and stand for the
  caller's. `ClearState` in such a list leaves the targets alone. What `0x40000` and `0x80000` say is not known. (medium-high)

In Level A both are `ListRules` of `Device::create_deferred`; without them a list is one of Direct3D 11.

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
| 22 DrawInstanced | (vertices; `first instance << 32 \| first vertex`; instances) | high |
| 240 | (depth texture, 0), just before a shader reads what the GPU notes about that texture. Accepted: nothing is compressed here | medium-low |
| 222, 223, DeviceX 69 | not known: a mask, (memory, float), (0). They are accepted | low |
| IDXGIOutput 15 | SetGammaControl. **Accepted, not applied**: a title uses it for the player's brightness setting. A curve that changes something is said once in the log | high |
| QueryInterface | a context answers "no" to ID3DUserDefinedAnnotation (names for a profiler), a target view to ID3D11DepthStencilView. The code seen that asks takes the "no" and goes on | high |
| Device | PC methods in PC slots, seen for 3 to 13, 15, 18, 20 to 24 and 27; GetImmediateContext is 41, one later than on the PC | high |
| DeviceX 59 to 65, 67 | CreateDmaEngineContext, IsFencePending, IsResourcePending, CreatePlacementBuffer, CreatePlacementTexture1D, 2D, 3D, CreateSamplerStateX (raw GPU sampler) | high; 67 medium-high |
| DMA context 9, 16 to 19, 22, 24 | CopyResource, InsertFence, InsertWaitOnFence, Submit, last error, FillMemoryWithValue, LZDecompress | 18, 19 medium; 24 medium-high; others high |
| Free functions | D3D11XCreateDeviceX, DXGIXPresentArray, D3DMapEsramMemory, XGComputeOptimalTileMode, XGComputeOptimalDepthStencilTileModes, XGComputeTexture2DLayout / 3DLayout, XGCreateTexture1D/2D/3DComputer | high (imports) |

## Textures in the console's memory

A title gets the numbers from `xg_x.dll`, writes the texels in tile order itself or reads them from its disc like that, and makes the texture over that memory.

* The GPU is of AMD's "Sea Islands" family. Modes, sizes and the order inside an 8 x 8 tile follow its public register reference and the open source drivers' descriptions.
* **The equation that picks pipe and bank was measured**, not looked up: 258 textures of a user's own copy of a game were untiled with candidate equations, and the
  right one is the one that leaves no jumps between neighbouring tiles. With it, differences across tile borders are those inside a tile (ratio 0.94 to 1.08 for elements of
  1, 4, 8 and 16 bytes), and all 258 have the size the game's files say. `test_tiling` repeats that with `NUE_D3D11X_TEXTURE_PACK`.
* Not confirmed by any sample: elements of 2 bytes, how banks rotate over the slices of an array in 2D modes, depth textures' own order (nothing reads them). Thick modes of
  volumes (19, 20) are not written.
* **ESRAM** is ordinary memory: the title reserves an address for it, and that is where the resource is.

`PlacedGpu` gives each resource over the title's memory a twin in the renderer. Buffers up to 64 KB are compared with their last upload at every use, since titles write constants
without telling anyone; of constants only the part that the draw reads. Textures and large buffers are uploaded, on the CPU, at the first use, and again when samples of them changed after `memory_changed()` (the title
flushed GPU caches or filled memory). Targets and depth live in the renderer only: **the title cannot read what the GPU drew in its own memory**, and two textures over the same
memory do not see each other, except depth.

* **When memory is looked at again.** `memory_changed(where, bytes)` is about what lies in that range, `buffers_changed()` about buffers over 64 KB (the title emptied only the
  first texture cache, bit 22 of the flags of `FlushGpuCacheRange`), `memory_changed()` about everything. Titles say the last one many times in a picture, so a texture that was
  the same 8 times is then looked at once per picture, and after 40 times once in four pictures: **a change that only such a flush tells of may show up to four pictures late.**
  It shows at once when a range tells of it that is not much larger than the texture (four times), and what copies, updates and compute shaders that write take from a texture is
  always what is there now, because that stays.

* **Depth textures at the same address share one texture of the renderer** when size, layers, mips, samples and the family of the format are the same: titles draw depth through
  one and read it through another. Several of different sizes can live at one address, as in the console's fast memory. A fill of a depth plane becomes a clear of each of them.
* **Memory that goes away.** Titles that stream give the memory of large levels back and go on drawing with the small ones. With `HostDesc::hold_memory`
  (`PlacedGpu::set_hold_memory`) textures and buffers over 64 KB are read only while the system layer keeps that memory; what is gone is left alone, and the renderer goes on with
  what it has (`PlacedStats::absent`). Buffers up to 64 KB are read at every use without asking, which would cost too much there: a title that frees one and draws with it stops.
* **Levels that are not loaded.** Titles make a texture with all its levels, load the small ones first and the large ones later or never. How the console keeps the GPU from
  reading the others is **not known**: nothing was found that the title writes for it. The layer goes by what is in the memory: views that shaders read begin at the finest level
  that is loaded, and are made again, under the same number, when levels arrive. A level counts as not loaded when some layer has only zeros in it and something else in a coarser
  level; before that is believed all of the level is read, so one texel is enough. Afterwards 32 samples, 1,024 if those are zero, and the next 64 KB of it are looked at each
  time, all of it when a range tells of it. A level with a few texels in it that no range tells of can take many pictures to appear: 4 MB, up to 256.

  What this gets wrong: a large level that is meant to be all zeros over smaller ones that are not is hidden; and while levels are hidden the shader's level numbers count from
  the first visible one, so `GetDimensions`, `Load` and `SampleLevel` see a smaller texture. A view of one level shows that level, loaded or not.

## What the GPU notes about multisampled textures

Titles of the console read the GPU's own notes in their resolve shaders. Here nothing is compressed, so the notes are constant and say so.

* **Fragment mask** (which stored colour each sample shows): an ordinary view, `R8_UINT` for 2 and 4 samples and `R32_UINT` for 8, over a multisampled colour texture. The layer
  gives a view of a texture of that size full of `0x02`, `0xe4` or `0x76543210`: sample n shows colour n (`device/fragments.cpp`). Seen with 4 samples; the other two follow
  the public drivers. Arrays are refused.
* **HTILE** (4 bytes for 8 x 8 pixels of a depth texture): a raw buffer with misc flag `0x20000` that the title never writes, probably over the ESRAM of the depth texture.
  Such a buffer without initial data starts with `0xfffff30f`, "not compressed, read the depth". With zeros the shaders take the whole texture as cleared. That nobody writes
  it is deduced from one title's code. A buffer the title places itself over the HTILE of a depth texture is not recognised.
* **Stencil** is read in the red component by those shaders, in green on the PC: views of stencil have it in both.

Three real shaders that copy multisampled depth and stencil like this were run by hand with made-up textures (no test in the repository does it): on NUE they copy the depth and
the stencil that were drawn, and the depth equals that of the PC's Direct3D 11, where the red component of stencil is 0.

## Coverage

Done: works and is compared with Direct3D 11, unless the note says otherwise.

| Area | State |
|---|---|
| Buffers, 1D / 2D / 3D / cube / array / multisampled textures, all views | done |
| Dynamic, staging, UpdateSubresource, copies, CopyStructureCount, resolve, GenerateMips | done |
| `GetDesc`: the number of mips, "all of them" and the format of a view, the targets of a blend state that is not independent | resolved as on Windows; fields Windows resets because the state ignores them come back as given |
| Vertex, pixel, geometry and compute shaders of model 4 and 5 | done; see the limits below |
| Blend, depth, stencil, raster state, scissors, 8 targets, storage views with hidden counters | done; wireframe and line drawing not compared |
| Draw, DrawIndexed, instanced, indirect; Dispatch, indirect | done |
| Constant buffers with offsets | done |
| Deferred contexts, lists, inherited bindings | done; lists that go on from the caller's state are compared with the same calls without lists |
| Compute shaders that read a texture they also write (one level from another) | with `BgfxGpuDesc::read_while_written`; without it they read nothing, as on the PC |
| Clears of targets, depth, storage | done |
| Queries: occlusion, predicate, timestamp, event | done; pipeline statistics give zeros |
| Fences, write at end of pipe | done; each one submits the work recorded so far |
| Present | done: `BgfxScreen`, one image, paced to 60 Hz. Tried with a window on Windows, no validation errors |
| Cache flushes, WaitUntilIdle, WriteEvent, Suspend, Resume, automatic flushing | accepted, counted and ignored: the renderer does its own synchronisation |
| Flush | sends the work from 500 draws or 64 MB of uploads on; a submission costs far more here than on the console. Fences, queries, `write_when_done` and presents always send it |
| Resources in memory of the game (CreatePlacement*) | done, one way: from the game's memory to the GPU |
| `XG*` layouts and tiling, ESRAM, raw GPU samplers | done, except thick modes |
| DMA contexts | copies, fills, fences; LZDecompress answers with an error, and the title decompresses by itself |
| Objects, SetFastResources, inline topology | done; Get functions of a context: pixel shader's textures and samplers, shaders, targets, states, viewports |
| Hull and domain shaders | missing (none in the shaders examined) |

## Shaders

DXBC is read and SPIR-V 1.3 written by this layer, without a library. Opaque custom-data blocks, which the console's compiler adds, are skipped. Every
Direct3D register number is kept: locations are registers, and a table says which slot each descriptor is.

`sample_pos` gives the standard positions, from a table. Vulkan devices that place samples elsewhere (`standardSampleLocations` false) would differ a little.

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

GitHub does this on Windows x64 and Linux x64 for every push that touches the layer, and builds it for Android ARM64 (`.github/workflows/legacy-d3d11x.yml`). `draw` and `game_draw`
need a graphics card: there they are built and not run. The console's interface is not part of it.

| Test | What it does |
|---|---|
| `format`, `shaders`, `context`, `lists`, `objects`, `tiling`, `placed` | no GPU: null adapter and translator, with shaders of our own (`shaders/*.hlsl`, compiled into `fixtures.inc` by `make_fixtures.py`) |
| `xone_start`, `xone_frame` | with `legacy_xone`: a title's calls through the bridge must reach the renderer as the same calls as through Level A (hashes of the null adapter) |
| `draw` | Windows: the same Level A calls on the PC's Direct3D 11 and on NUE's bgfx, images compared. Without the adapter it compares the driver with WARP, which checks the drawings |
| `game_shaders` | translates every shader of a pack; skipped without one |
| `game_draw` | Windows: runs the shaders of a pack with made-up inputs on both. Every shader is tried on WARP first, so one that does not end never reaches the GPU, and WARP has the casting vote when the driver of Direct3D 11 and NUE do not agree: under load that driver sometimes draws half the points of one shader |

A pack is a file the user makes from their own copy of a game: repeated `{u32 size, 12 bytes of name, DXBC}`. `NUE_D3D11X_SHADER_PACK` names it and
`NUE_D3D11X_SHADER_STEP` takes every n-th shader. Packs never enter the repository. `NUE_D3D11X_VALIDATION=1` turns on the Vulkan validation layer where it is
installed (`VK_ADD_LAYER_PATH`); its errors fail the test. `NUE_D3D11X_MINIMUM=1` keeps the renderer to the least
Vulkan allows a device to have and `NUE_D3D11X_UNIFORM_RANGE=16` reads every constant buffer as a storage buffer. `NUE_D3D11X_DUMP`, `NUE_D3D11X_REFERENCE=warp` and `NUE_D3D11X_GAME_ONLY` help to look at one case.

Results on 2026-12-25 (AMD integrated GPU, Windows 11, no validation errors), `draw` on 2026-12-26:

* `draw`: 16 drawings, every image equal to Direct3D 11 (at most one step of 1/255 at the edges of a blend, a filter or a resolve). The last one has its textures in memory of the caller. Then 40 rounds of
  fences, flushes and values with and without work between them.
* 6,115 shaders of a game: all translated. SPIRV-Tools found 6,114 of them valid; the last one, with `sample_pos`, runs without a word from the validation layer.
* `game_draw`: 111 pixel shaders, 248 vertex shaders and 10 vertex and pixel shader pairs that fit each other, a sample over the whole pack: no value more than
  1/255 away. 15 pixel shaders and 11 pairs were left out because WARP does not finish them with made-up inputs, 4 because they write neither colour nor depth.
* The same with every constant buffer read as a storage buffer: 12 drawings, 64 pixel shaders, 118 vertex shaders and 9 pairs, all equal (one vertex shader by WARP's vote).
* With the least Vulkan allows a device to have (`NUE_D3D11X_MINIMUM=1`): what fits is equal; 27 of 64 pixel shaders and 1 of 118 vertex shaders are refused with a message,
  for their textures or storage buffers.

Not covered by these: compute and geometry shaders of a game (translated, not run), speed, long runs.
