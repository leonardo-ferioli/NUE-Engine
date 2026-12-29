# Fragments: texture stages, register combiners, fog, alpha test

The part of the 3D class behind the rasteriser. `KelvinState` (what the methods set) comes in; a SPIR-V fragment shader and its constants go out. The three functions are in `interface.hpp`.

```cpp
const Key key = fragment_key(state);                            // words: the shader of a key is always the same one
const TranslatedShader shader = fragment_shader(key);           // for a cache by key; its bindings say which stages read a texture
fragment_constants(state, target, constants);                   // every draw; no shader depends on them
```

| File | |
|---|---|
| `texture_view` | how a texture has to be delivered: shape, channels, sizes, signs. The texture part asks the same functions |
| `stage_programs` | the 18 programs of the four texture stages |
| `sampling`, `coordinates`, `texel` | a read: borders, texels as coordinates, colour key, kernels, depth comparison; cubes and planes in each other's place; bytes, signs and the vectors of dot products |
| `combiner_state`, `combiners` | the combiners' words as fields and without what has no effect; the combiners as a shader |
| `finish` | alpha test, and the depth where the shader writes it |
| `flags`, `layout`, `shader`, `constants` | what is in a key, what is in which row of the constant buffer, and the functions of `interface.hpp` |
| `writer` | inputs, textures and the end of a fragment, beside the values of `vertex/code.hpp` |

A shader is one block of straight code. What kills a fragment is collected, and one branch at the end acts on it, so that every texture keeps its derivatives. A key has what changes the code; colours,
references, matrices and sizes are constants.

## What is implemented

**Stage programs.** None, 2D, 3D, cube, pass through, clip plane, bump, bump with luminance, BRDF, dot products to 2D, to 3D, to a cube, to depth, alone, with a reflection of an eye that
the coordinates or a constant give, with a diffuse and a specular read of one normal, and reads by alpha and red or by green and blue. All eight ways to make a vector of a texel. Each program reads
each kind of texture, as on the console: a cube as a plane and a plane as a cube too.

**Reads.** Division by q; coordinates in texels for textures in rows; border texels, which are part of the texture, also around the faces of a cube; signed channels, each by its own flag; Y16 and YB16YA16 as bytes; the
four colour key modes, before the linear filter; alpha kill; the eight comparisons of depth textures, fixed and floating, before the linear filter; both kernels.

**Combiners.** One to eight stages with constants for all or for each; the eight mappings, both parts, dot products, the selection by the low or the high bit of spare 0's alpha, bias and
scales, blue to alpha; the final combiner with product, sum, complements and clamp; spare 0 where it has no words.

**The end.** The alpha test on bytes; fog as a factor of the vertices, or for each fragment in the exponential modes; colours of two sides; flat shading; the depth of a quotient of dot products, and of the w-buffer
(`290` bit 16), cut to whole numbers unless the depth buffer has floats.

**Accepted and ignored.**

| | |
|---|---|
| a program in a stage where it cannot stand, the numbers 13 to 1F, and a stage that is off | (0, 0, 0, 1) and no read |
| a source that is not before its stage | stage 0 |
| results to a constant, to fog or to registers 6, 7, 14 and 15 | dropped |
| the slope of the shadow comparison (`1E68`) | nobody has published what it does |
| kernels other than 1 and 2 | quincunx |

## How a texture has to arrive

`texture_view()` says it for a stage, and `texture_view.hpp` in full. In short: the chip's own channels, 0 to 1; a texture with border whole, as it lies in memory; Y16 as R16, YB16YA16 as R16G16; depths as a part of
`depth_maximum()`. And one thing that is easy to miss: **a channel that the state calls signed arrives with the highest bit of its byte inverted** (`inverted`), unless the format is compressed. 80 arrives as 00
and 7F as FF, so a filter between -1 and 1 passes through 0 as on the console. A surface that was drawn and is now read with signs needs a copy like that.

## Missing

- **The depth range** (`394`, `398`) does not cut a depth that a shader writes, nor does the polygon offset add to it.
- **Depth textures with levels** are read at level 0.
- Window clip rectangles, logic operations, blending and the coordinates of point sprites are the draw part's. A point sprite's stage 3 needs coordinates from 0 to 1, and with a texture in rows they are texels, so one texel
  covers the point there as here. The draw part must not clip by depth when a shader writes it.

## Where it differs from the console

- **Precision.** The console's combiners work with 9 bits and a sign. Here they are floats, so a result may be one step of 255 away, and a selection by the low bit of a computed alpha may go the other way.
- **The BRDF program** is only approximated: it follows the public descriptions (two directions as pairs of 16-bit angles, a volume over both thetas and the difference of the phis). The pictures from a console
  do not show enough to check it.
- **Filtering** is the renderer's, except where the shader does it: the weights and the choice of a level are those of the GPU. The colour key of a texture with levels is compared after the filter. A kernel is used
  when either filter asks for it, whichever way the texture is scaled.
- **Derivatives** are the renderer's too. Where a plane is read as a cube, or a cube as a plane, the coordinates jump along the edges of the faces, and the level with them.
- **Vectors from two signed numbers with 16 bits** (mappings 5 and 6) follow the pattern of the 8-bit ones; no reading was found.
- **Beyond the border texels** of a bordered texture the sampler repeats or mirrors the whole of what lies in memory, not the picture inside the border.
- **The colour key of formats with fewer than 8 bits** in a channel compares the bytes after they were widened. Only 8888 has been measured.
- **An equal depth** in a 24-bit buffer may differ by one from a depth of the same value that the rasteriser made: floats have 24 bits.
- **0 / 0** in a quotient for the depth gives the farthest one.

Not measured by anybody, as far as we know: blue to alpha in a stage where two results name one register.

## Where the behaviour comes from

nxdk_pgraph_tests (MIT) and its pictures from a console (CC0): which product a shared register keeps, selection, clamps, sum of the final combiner, signs in 2/255 and shifts in 1/128, vectors of dot products, depths of quotients,
reads of a vector without length, colour key, alpha kill, direction of the depth comparison, both kernels. envytools (MIT): registers. OpenGL's NV_register_combiners, NV_register_combiners2 and NV_texture_shader 1 to 3: the
programs and the arithmetic in general. xemu (LGPL): how the console's combinations of program and texture kind behave, read and not copied; where the pictures say something else, as with a shared register, they are followed.
`docs/THIRD_PARTY_XBOX.md` has the commits.

## Tests

`tests/legacy/xbox/gfx`. The shaders run on the CPU, in the interpreter of `spirv_eval.hpp`, with textures that are functions, and `spirv-val` checks them on Linux. No renderer and no game has seen a
shader of this part yet.

| | |
|---|---|
| `fragment_combiners` | mappings, scales, selection, shared registers and the final sum against readings from the console; constants of each stage; Direct3D's usual set-ups; 1500 random states against combiners in plain C++ (`fragment_eval.hpp`), to 1/1000 |
| `fragment_other_combiner` | random states against the combiners of xboxrecomp in C (`third_party/`), without the four cases where the console does something else |
| `fragment_stages` | every program, and what it reads where; bump, luminance, vectors, quotients and vectors without length against readings from the console; shapes that do not match; 600 random states that must give a colour from 0 to 1 |
| `fragment_sampling` | texels, borders, signs of each channel, 16-bit formats, colour key, alpha kill, the eight comparisons in three formats, a shadow map between texels, both kernels at 81 places |
| `fragment_finish` | alpha test, two sides, flat colours, fog curves, w-buffer, what a key depends on and what not, bindings, damaged keys |
