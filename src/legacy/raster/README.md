# The renderer of the command streams

The chips of older consoles had no API and no shaders: a game wrote commands or registers, and a chip with fixed functions drew. The graphics layer of each console interprets its own stream, keeps the chip's state
and memory, and draws through this module: textures, one kind of vertex, pixel programs made of a few operations, passes, copies, reading back. PlayStation, PlayStation 2, PSP and Nintendo 64 use it, and Dreamcast,
Saturn and Game Boy after them. It names no console.

Module `nue_legacy_raster`, option `NUE_WITH_LEGACY_RASTER`, depends on `nue::nue` alone. Tests `nue_test_legacy_raster_*`. The output on a graphics card is a module apart, [bgfx/](bgfx/README.md).

| Header (`include/nue_legacy/raster/`) | What | Sources |
|---|---|---|
| `types.hpp`, `program.hpp`, `device.hpp` | the interface: `Device`, `PixelProgram`, `ProgramBuilder` | `program.cpp` |
| `null.hpp` | `NullDevice`: hashes every call, keeps uploads, reports mistakes | `null.cpp` |
| `software.hpp` | `create_software_device`: draws on the CPU, slowly and the same on every host. The reference for pixels | `software/` |
| `surfaces.hpp` | `TextureCache`, `TargetPool`, `hash_memory`: pictures that live in guest memory | `surfaces/` |
| `screen.hpp` | `Screen`: shows a picture that the CPU made | in the header |
| `bgfx/device.hpp` | the module `nue_legacy_raster_bgfx`: NUE's bgfx | `bgfx/` |

## For a team that comes to it new

In the family's `consoles.cmake`: `include(src/legacy/mips/cmake/NueLegacyModules.cmake)`, then `nue_legacy_require(raster)`; link `nue::legacy_raster`.

A chip whose picture is a grid that the CPU can calculate exactly (Game Boy, the Saturn's layers) draws into its own array and shows it: `Screen(device).show(160, 144, Format::rgb5a1, pixels, pitch)`. Nothing else is
needed. A chip with triangles, or one that is to be drawn in a higher resolution, goes the longer way:

```cpp
// 1. A program for each combination of the chip's functions that occurs, kept by a key of the bits that matter.
ProgramBuilder b;
auto texel = b.sample(0, b.texcoord());
auto color = b.mul(texel, b.color0());
b.discard(b.less(ProgramBuilder::alpha(color), b.constant(0)));
b.output(color);
Program program = device.create_program(b.finish("modulate"));

// 2. Vertices in clip space. A chip that works in pixels: x * 2 / width - 1, 1 - y * 2 / height, w = 1.
// 3. Draws inside a pass, in the order of the stream. They take effect one after the other.
PassDesc pass;
pass.color = target.color;
pass.depth = target.depth;
device.begin_pass(pass);
DrawDesc draw;
draw.program = program;
draw.vertices = vertices;
draw.textures[0] = cache.get(key, address, memory.subspan(address, bytes), [&] { return decode(...); });
draw.constants = constants;
device.draw(draw);
device.end_pass();

// 4. At the vertical blank.
device.present(target.color, {});
```

Tests of a layer: on `NullDevice` the hash of a recorded stream (it must not change) and `errors()` (it must be empty); on the CPU device the pixels, against what the chip's rules say. No test needs a graphics card.

What a sampler or a blender cannot do belongs in the program: `fetch` reads whole texels, `r8` and `r16` textures hold memory as it is, the bit operations take it apart (`scenes::palette` in
[software_scenes.hpp](../../../tests/legacy/raster/software_scenes.hpp) reads 4-bit indices and their palette), and `target()` is the colour that is there, for blends that no blender has.

### Pictures in guest memory

`TextureCache::get` gives the texture for bytes at an address and decodes only what it has not seen. Tell it about every write to guest memory (`wrote`), or make it with `check_every_frame`, when nobody knows who writes.
A picture is found by its key and its bytes, so a texture at two addresses is one, and memory that changes back finds the old one. `end_frame` lets go of the oldest when the budget (device bytes) is exceeded, but of none
that the last frames used.

`TargetPool` knows which part of guest memory is newer on the device. The order of things, for a layer:

| When | Do |
|---|---|
| the stream sets a frame buffer | `Target& t = pool.at(address, stride, width, height, layout)`, outside a pass. The height is often unknown: say what is known, it grows |
| `t.stale` | `pool.reading(range of t, write_back)` for what others drew there, load the pixels from memory, `t.stale = false`. Not needed when the game clears all of it |
| after drawing | `pool.drew(t)` |
| a texture's address is in a target | `pool.containing(address, &row, &column)`: use its `color`, or `reading` and decode the memory |
| the CPU or a transfer reads memory | `pool.reading(address, bytes, write_back)` before |
| it writes | `pool.reading` before, when it writes only a part of a target; then `pool.wrote` (and `cache.wrote`) |

`leaving` writes back a target whose address gets another layout; `grown` loads what memory has beside the old size. Ranges are whole rows: `stride * height` bytes, the padding too.

## What a device does

The CPU device is what these words mean when two devices disagree. A new one has to match this table; the scenes of `software_scenes.hpp` are there to compare them.

| | Rule |
|---|---|
| Triangles | corners to 1/256 of a pixel, to the nearest; a pixel is drawn when its centre is inside, on edges by the top-left rule. Seen: `w > 0`, `0 <= z <= w`, inside viewport and scissor. An empty viewport is all of the target and an empty scissor is the viewport: a layer whose own scissor is empty leaves the draw out |
| Lines | one pixel wide, the diamond rule: a line draws the pixel it begins in and not the one it ends in, so a chain draws each pixel once |
| Points | one pixel, the one that holds the place; on a border the one to the right and below. Give centres (`x + 0.5`) |
| Between the corners | divided by `w`; the same value at all corners is exactly that value at every pixel |
| Depth | 24 bits, `round(z * 0xFFFFFF)`; `n / 0xFFFFFF` as a float comes back as `n`. `write` works without `test` (a backend sets "always" for it) |
| `bias` | added after the division, then cut to 0..1. `position()` has the biased depth; a depth that the program writes is taken as it is |
| Stencil | reference on the left (`less`: reference < kept), both sides masked; `increment` and `decrement` stop at 255 and 0 |
| Blending | source, target, constant and result are cut to 0..1, but not on `rgba16f`; `min` and `max` ignore the factors; in alpha the colour factors are the alpha ones |
| Writing | to the nearest step, a half upwards; NaN is 0. `rgba16f`: half to even. Channels that a format lacks read as 0, alpha as 1 |
| `sample` | the level of detail is one for each block of 2 x 2 pixels, from the differences to its upper left one; above 0 `min`, else `mag`; the nearest level with a half to the larger picture |
| `sample_level` | the same with `a.z` as level of detail |
| `fetch` | coordinates and level to the nearest whole number; outside of the texture zeros |
| Whole numbers | lanes are rounded, half to even; below 0 and NaN: 0; shifts by 32 and more: 0 |
| `min`, `max` in a program | of NaN and a number: the number, so `clamp01(NaN)` is 0 |
| `copy` | bytes as they are for the same size and format, also within one texture; otherwise from the centre of each pixel, linear without what lies outside of the rectangle. Depth is never mixed |
| `read_back` of `Format::depth` | words of 32 bits: depth in the low 24, stencil in the high 8 |
| What nobody wrote | a new texture and `Load::discard`: every byte is 0xCD here, anything elsewhere |

## State

| | |
|---|---|
| Implemented | everything in `device.hpp`: the five colour formats and depth, all operations, samplers, factors, tests, topologies |
| Accepted and ignored by the CPU device | `PresentDesc::aspect` and `filter`: `presented` gets the pixels of `source` as they are |
| Refused, with one line in the log for each kind | what the null device reports too, and: attachments of different sizes, a colour attachment without `TextureDesc::target`, a depth buffer as a texture (reads as zeros), copies between colour and depth, viewports more than 32768 pixels away. Constants and textures that are not given are zeros |
| Not exact | places farther out than about 10^12 pictures, where the numbers of a float no longer say where an edge goes |
| Missing | nothing of the interface. It is slow: made for tests and small pictures, one thread, every pixel by itself |
| Left to the layer | `TargetPool` lets go of no target by itself: a game that draws at ever new addresses fills the memory of the graphics card until somebody calls `clear` (`Target::last_used` says which are old) |

How it differs from a graphics card: filters mix with the whole precision of a float where cards have 8 bits of weight, so a mixed colour can be one step apart; `exp2` and `log2` are right to the last bit; the helper pixels
of a block outside of the triangle are calculated like the others.

`software/`: `numbers` (rounding, half precision, `exp2`, `log2`), `surface` (formats), `sampling`, `runner` (programs), `clip` and `geometry` (which pixels, and what is between the corners), `output` (depth, stencil,
blending), `draw`, `copy`, `device`. Nothing in it depends on the host: basic operations in a fixed order, no fused multiply and add (`#pragma STDC FP_CONTRACT OFF` in every file), no function of the C library that is not
exact.

## Tests

`tests/legacy/raster/`. `software_support.hpp` gives every call of a test to the CPU device and to the null device, and fails when the null device has something to say.

| Test (`nue_test_legacy_raster_`) | What it checks, and against what |
|---|---|
| `null`, `program` | the null device; the builder, `check()` and the hash of programs |
| `software_coverage` | small pictures counted by hand: triangles, centres on edges, culling, viewport, near and far limit, a corner behind the eye, lines, points; squares cut into random triangles, where every pixel must be drawn once |
| `software_interpolation` | 1/2 and 1/5 by hand; random corners, also behind the eye, against Cramer's rule in clip space; levels of detail; blocks of four against single pixels |
| `software_output` | all factors and operations of the blender against the formula in doubles; formats, masks; depth, bias, stencil by table |
| `software_program` | each operation against its definition; `exp2` and `log2` against the C library, all half-precision numbers; 4-bit indices with a palette in `r16` memory against the same decoding in C++ |
| `software_textures` | formats against their description; wrapping by walking along the row, filters by the mean of four; copies, presenting, refusals |
| `software_scenes` | whole pictures: the null device takes every call, places worked out by hand, and a hash of each picture, which x64 and ARM64, Linux and Windows must share. The hashes come from `software_scenes.py`: it draws the five pictures a second time by the table above, row by row and in exact fractions (run by hand, not in CI) |
| `surfaces_textures` | what decodes again and what not, writes beside a texture, keys, budget, levels, the hash |
| `surfaces_targets` | a small guest with memory: draw, read back once, write by the CPU, grow, another layout, targets over each other |

## Origin

All of it was written for NUE. The rules are those of the specifications of Vulkan and Direct3D (top-left rule, diamond rule, level of detail, blending), read for behaviour. No code was brought from outside.
