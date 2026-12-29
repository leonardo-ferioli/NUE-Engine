# Textures and samplers

From the words of a texture stage and the bytes in the console's memory to a view and a sampler of the renderer. The draws ask through `TextureCache` in `interface.hpp`; a host that wants more has `cache.hpp`:

```cpp
auto textures = make_texture_cache(gpu, ram, surfaces, ids, {.budget = 256 << 20, .log = machine_log});
const TextureCache::Bound b = textures->bind(state, stage);     // both null: the stage is off
textures->changed(physical, bytes);                             // the chip wrote there: a target, a copy, a report
textures->end_frame();                                          // once per frame
```

| File | |
|---|---|
| `format` | the table of the colour formats: layout, bytes, what the bits mean, what the renderer gets |
| `convert`, `convert_depth` | a row of texels into the renderer's |
| `blocks` | compressed blocks: the order they have in a volume, and their colours for what cannot stay compressed |
| `swizzle` | Morton order, both ways; the surfaces use it too |
| `layout` | where levels, faces, slices and borders lie; address, palette |
| `picture` | what a texture becomes in the renderer, and one level of it |
| `hash`, `watch` | whether the memory changed |
| `sampler` | filters, levels, address modes, border colour; one sampler for each description |
| `cache` | which textures there are, and which go |

## The formats

Numbers of `kTextureFormat`, bits 8 to 15: in Morton order / in rows. 8888 is B8G8R8A8_UNORM, whose bytes are those of the console's A8R8G8B8. Channels with fewer than 8 bits are widened by repeating their highest
bits, and a channel that the format does not have is 1.

| Format | Numbers | Becomes | |
|---|---|---|---|
| Y8 | 00 / 13 | 8888 | r = g = b |
| AY8 | 01 / 1B | 8888 | r = g = b = a |
| A8 | 19 / 1F | 8888 | r = g = b = 1 |
| A8Y8 | 1A / 20 | 8888 | |
| G8B8 | 28 / 17 | 8888 | r = b and a = g |
| R8B8 | 29 / 16 | 8888 | g = b and a = r |
| A1R5G5B5, X1R5G5B5 | 02 / 10, 03 / 1C | 8888 | |
| A4R4G4B4 | 04 / 1D | 8888 | |
| R5G6B5 | 05 / 11 | 8888 | |
| R6G5B5 | 27 / 37 | 8888 | Direct3D's bump map with luminance, L6V5U5 |
| R5G5B5A1, R4G4B4A4 | 38 / 3D, 39 / 3E | 8888 | |
| A8R8G8B8, X8R8G8B8 | 06 / 12, 07 / 1E | 8888 | |
| A8B8G8R8, B8G8R8A8, R8G8B8A8 | 3A / 3F, 3B / 40, 3C / 41 | 8888 | |
| I8 with a palette | 0B | 8888 | 256, 128, 64 or 32 colours of A8R8G8B8 |
| YUY2, UYVY | - / 24, - / 25 | 8888 | r = Y, g = Cb, b = Cr. The console filters them so, and makes RGB of the finished pixel |
| A4V6YB6A4U6YA6 | - / 34 | 8888 | the same, with an alpha for each texel |
| DXT1, DXT2 and 3, DXT4 and 5 | 0C, 0E, 0F | BC1, BC2, BC3 | the same blocks. 8888 when a side is shorter than four texels, when there are a border and levels, or when the renderer has no BC |
| Y16 | 32 / 35 | R16_UNORM | the shader takes the two bytes apart |
| YB16YA16 | 33 / 36 | R16G16_UNORM | the same |
| depth Y16 | 2C / 30 | R16_UNORM | |
| depth X8Y24 | 2A / 2E | R32_FLOAT | the part of FFFFFF; every one of the 2^24 values comes back from the float |
| depth Y16 float | 2D / 31 | R32_FLOAT | the part of 511.9375 |
| depth X8Y24 float | 2B / 2F | R32_FLOAT | the part of 1e30, where Direct3D 8 has its far plane |

That is 55 of the 66 numbers from 00 to 41. The others, **08 09 0A 0D 14 15 18 21 22 23 26**, have no meaning that anybody has published: the stage reads black, and the log says it once for each of them.

`fragment/texture_view.hpp` says how the shader wants all this: sizes of the memory, signed channels with their highest bit inverted. Both parts ask the same functions.

## When a texture is read again

A game writes into a texture without telling anybody. So the memory is compared with 64-bit numbers of what was uploaded, sixteen numbers for each page of 4 KiB; each number is made of four lines of 64 bytes that
stand 1 KiB apart.

| When a stage binds it | is compared |
|---|---|
| first time in a frame, up to 64 KiB | all of it |
| first time in a frame, larger, and new or changed within the last 8 frames, or not bound in the frame before | all of it |
| first time in a frame, larger, and at rest | one sixteenth of each page, the next one with each frame |
| again in the same frame, changed within the last 8 frames | all of it up to 64 KiB, else a sixteenth |
| again in the same frame, at rest | nothing |
| any time, pages that the chip wrote since (`changed()`) | those pages |

One difference anywhere, and all of the texture is compared at once, so that no draw gets half of a new picture. Then the levels and faces that have a page with a difference are uploaded, and no other.
A palette is part of a texture's name, by a number of all its colours at every bind: one that goes round makes each texture once.

What a game could do that this does not see at once:

- change less than about 1 KiB in one piece of a texture of more than 64 KiB that rested for 8 frames: it is seen up to 16 frames later, and all together;
- write a texture in the middle of a frame, after a draw that read it, when it did not change in the last 8 frames: that frame still has the old one, the next one is right;
- change a byte so that the 64-bit number stays the same: one chance in 2^64.

## What is implemented

- Flat textures of one and two dimensions, volumes, cubes; levels, as many as the format word says and the LOD clamp lets the sampler reach; faces at multiples of 128 bytes; border texels; both memory objects.
- A drawn surface instead of the memory where `SurfaceSource` has one.
- Filters: nearest and linear in each direction, levels nearest and linear, 2 to 8 taps of anisotropy also with the nearest filter, LOD bias (5.8 with a sign) and both clamps (4.8). Both kernels as linear: for flat
  textures the shader does them.
- Wrap, mirror, clamp, border with its colour in the form that each format has in the shader.
- A budget in the renderer (`TextureOptions::budget`, 512 MiB): above it goes what was not bound for the longest time. What the current frame used stays, even above the budget, until the frame ends. A
  texture that nobody bound for 120 frames goes too.

**Accepted and ignored.** The limits of the memory objects; the maximum LOD of a texture in rows, which has one level; cylinder wrap (it changes coordinates between vertices, not the read) as plain wrap; the width
and height bits of the format word for a format in rows.

**Named in the log, and black.** A format without a meaning, a cube or a volume in rows, a cube that is not square, a size that no renderer has, bytes outside of RAM, a palette outside of RAM, a texture that the
renderer refuses.

## Missing

- **YUV to RGB.** The console does it behind the fog, by bits 28 to 31 of `kControl0` (10000000 with BT.601 of 16 to 235, 20000000 of 0 to 255). That is the end of the fragment shader or the draw part. Until then
  such a picture arrives as Y, Cb, Cr.
- **A target read with signed channels** comes from the memory, since `SurfaceSource` has no way to ask for inverted bits. The log says it once.
- **OpenGL's clamp (5) with a linear filter** mixes half of the border into the very edge on the console. Here it is a clamp to the last texel.
- **Wrap and mirror of a texture with border texels** repeat all of its memory, not the picture inside.

## Where it differs from the console

- **Filters** are those of the GPU: the weights, the choice of a level and the anisotropic taps are its own. Around a cube it filters over the edges of the faces; hardware of the console's time stays within a face, which is what
  the border texels of a cube are for.
- **16-bit formats and depths** are filtered as numbers, not byte by byte. The shader reads them where it matters.
- **A depth of 24 bits as a float with exponent FF** (infinity, no number) counts as the greatest one, since no comparison with those is true.

Nobody has measured, as far as we know:

- where the smaller levels of a texture with border texels lie (here: each has its own border of four texels and is at least 16 wide, as level 0 is);
- the formats 3D, 3E and 34 (here: by their names, 3D and 3E as those of Direct3D);
- an index beyond the end of a short palette (here: it begins again);
- the border colour of a depth texture that is neither 0 nor white.

## Where the behaviour comes from

nxdk_pgraph_tests (MIT) and its pictures from a console (CC0), measured pixel by pixel: how channels are widened, which channels a format of two bytes gives, alpha 1, the order of blocks in a compressed volume (that of
OpenGL's NV_texture_compression_vtc), four texels of border, anisotropy with the nearest filter, the clamps, the conversion of YUV after the fog. envytools (MIT): registers and numbers. xboxrecomp (MIT): names of 3D and 3E.
`docs/THIRD_PARTY_XBOX.md` has the commits.

## Tests

`tests/legacy/xbox/gfx`, on Linux and Windows on x86-64 and Linux on arm64, in the workflow `legacy-x86`. The renderer there is `NullGpu`, whose memory is compared; no picture of a GPU has been looked at, and no game. All seven
ran there and passed, in the three jobs with every module and in the one with this module alone; nothing here is only compiled.

| | |
|---|---|
| `texture_swizzle` | 360 sizes against a version that takes the bits one by one, there and back; the time against a plain loop of one texel after the other: at least one and a half times as fast in the run of `9059a1d7`, from 64 to 1024 texels a side with 1, 2 and 4 bytes, on all three machines |
| `texture_format` | the table against the shader's lists; corners of every channel of every format; signs; all 2^24 depths there and back |
| `texture_blocks` | DXT blocks computed by hand; the order of a volume, every block once |
| `texture_layout` | offsets of levels, faces and slices, borders, rows, sizes that are none; the same sizes as the shader; the picture of smaller levels inside a border |
| `texture_cache` | every texel of a mip chain, a cube, a volume, rows, blocks; an animated palette; memory in pieces; what is outside of RAM; budget and age; targets |
| `texture_changes` | no upload when nothing changed; every rule of the table above, by counting uploads |
| `texture_sampler` | every filter code, bias, clamps, taps, modes and border colours; no two samplers alike |
