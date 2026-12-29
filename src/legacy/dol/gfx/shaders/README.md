# The console's pipeline as shaders

GameCube and Wii have no shaders: a unit of matrices and lights (XF), and up to sixteen stages of integer arithmetic for the pixel (TEV), both set up by registers. This folder
writes a SPIR-V vertex shader and a pixel shader for each set-up. The interface is `include/nue_legacy/dol/gfx/shader.hpp`; the tables of locations are there.

| File | |
|---|---|
| `fields.hpp` | the bits of the registers, with names |
| `key_vertex.cpp`, `key_pixel.cpp` | what of a state is code. Bits that nothing reads are 0, so that states which draw alike share a shader |
| `fill_vertex.cpp`, `fill_pixel.cpp` | everything else: the uniform buffers, the vertex layout, the viewport |
| `code.*` | arithmetic above the kit's `Module`: works out what is known already, keeps count of the values that fit a byte |
| `vertex.*`, `vertex_light.cpp`, `vertex_texgen.cpp` | the vertex shader: position, colours, coordinates |
| `pixel.*`, `pixel_indirect.cpp`, `pixel_tev.cpp`, `pixel_end.cpp` | the pixel shader: inputs and textures, coordinates of the stages, the stages, what follows them |
| `note.*` | one line in the log for each setting that is not carried out |

The code is NUE's own. The rules come from the documents, from the measurements that `docs/THIRD_PARTY_DOL.md` names, and from reading Dolphin (GPL) and Aurora (MIT) for
behaviour; nothing of either is in here.

## What is carried out

- **Position**: matrices by the index of each vertex, both projections, the viewport with mirrors, the scissor's offset, a depth range beyond 0..1, and the console's sampling
  point at 7/12 of a pixel instead of its middle.
- **Light**: two channels, colour and alpha apart, eight lights, material and ambient from registers or vertices, diffuse none, with sign and clamped, attenuation none,
  specular and spot.
- **Coordinates**: eight, from thirteen sources, 2x4 and 3x4, the second transform with its normalisation, emboss, ramps from lit colours, the rule for q = 0.
- **TEV**: sixteen stages, swap tables, all constants, bias, scale, clamp, the comparisons, in 32-bit integers with the console's rounding.
- **Indirect textures**: four look-ups with their scales, formats, bias, matrices of all kinds, wraps, adding the coordinate before, bump alpha, the unmodified level of detail.
- **End**: alpha test, fog of every kind with the range adjustment, Z textures (8, 16, 24 bits, added or instead), dither, six bits a channel, the constant alpha, by a second
  output when the frame buffer blends by the other one.

## What is different from the console

| | Here | On the console |
|---|---|---|
| Z freeze (BP `0x00` bit 19) | not carried out, said in the log | the depth plane of the last triangle stays for those that follow |
| Coordinates round a cylinder (BP `0x30` bit 17) | not carried out, said in the log | the set-up unit takes the shorter way round |
| Frame buffers of 16-bit colour (RGB565) | written with 8 bits a channel, said in the log | rounded to their bits |
| Anti-aliased pixels | one sampling point | three, wherever the game puts them |
| Position between the vertices, level of detail | the host's precision and formula | fixed point, a coarser formula |
| Near plane | two units of 2^-24 further out | exactly there. Without this a last bit of a sum would clip what lies on it |
| Direction of a light | made one long before use | used as it is. Games write unit vectors |
| Share of each light | rounded, then added | the same as far as is known; Dolphin's software renderer cuts the sum off instead. At most one step for each light |
| Bump alpha of a stage that chooses none, or whose look-up is missing | 0 | not measured. Dolphin's hardware renderer keeps the last one |
| An indirect look-up that is not there | the coordinate stays, said in the log | noise |
| Diffuse function 3, fog 1 and 3, Z operation 3 | taken as clamped, linear, instead; said in the log | not documented |
| Emboss | s by the stream's second vector, t by the third, as in Dolphin | Aurora has them the other way round |

Belongs to the renderer, not to shaders: logic operations, blending and its factors, culling, the width of lines and points, the bounding box, copies.

A renderer that draws `n` times larger divides `VertexUniforms::viewport[0..1]` by `n` and sets `PixelUniforms::target[1..2]` to `1 / n`. One without a second source for
blending turns `PixelKey::destination_alpha == 2` into 0 or 1 before it makes the shader: with 0 the pixels are right and the alpha that is written is not, with 1 the other way.

## Tests

`tests/legacy/dol/gfx/test_shader_*.cpp` run the modules with the evaluator of the SPIR-V kit. `test_shader_reference.hpp` is the pixel pipeline once more, as plain integer code
that reads the registers and knows nothing of keys, so that a field which a key leaves out by mistake is a different colour.

| Test | |
|---|---|
| `tev` | results by hand; each of the 64 modes with numbers at the edges; 3000 random set-ups, 150 with sixteen stages |
| `indirect` | offsets by hand; 3000 random set-ups with textures that differ in every 1/128 of a texel; the gradient that chooses the level of detail |
| `end` | the 256 alpha tests; fog by hand and 1500 random ones; Z textures; dither; which alpha is written |
| `light` | each kind by hand; 1500 random set-ups against double precision; every bit of a channel's register, turned, shows |
| `texgen` | 1500 random set-ups; q = 0, numbers that are none, missing sources, ramps, emboss; every bit of the registers, turned, shows |
| `fields` | whether the comparison with the reference can fail: for each of 61 fields of the pixel's registers, a shader made with a bit of it turned differs, ten times at least |
| `position` | 2000 random views down to the pixel and the 24-bit depth |
| `keys` | what does not change a key and what does; bits turned at random: the same key, the same picture; 1500 states of random bits load, run and fit together |

All of them run in CI (workflow `legacy-ppc`) on Linux x64, Linux ARM64 and Windows x64; for Android ARM64 the module and its tests are compiled only.

They compare with the description, not with a console: a rule that is described wrongly is wrong in both. No graphics card has run these shaders, and no game was drawn.
