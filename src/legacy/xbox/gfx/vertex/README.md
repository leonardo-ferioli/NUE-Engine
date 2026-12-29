# Vertices: programs, fixed function, data

The part of the 3D class before the rasteriser. `KelvinState` (what the methods set) and a `Batch` (what a game wants drawn) come in; a SPIR-V vertex shader, its constants, and
vertices with indices that a modern renderer draws go out. The four functions are in `interface.hpp`.

```cpp
Vertices v;
if (!fetch_vertices(state, batch, host, v)) return;             // nothing to draw, or an array outside RAM
const Key key = vertex_key(state, v.attributes);                // words: the shader of a key is always the same one
const TranslatedShader shader = vertex_shader(key);             // for a cache by key
vertex_constants(state, {640, 480}, constants);                 // every draw; no shader depends on them
```

| File | |
|---|---|
| `program_decode` | the words of a program as instructions |
| `program` | a program as a shader |
| `fixed`, `fixed_lights`, `fixed_texgen` | transform, skinning, fog distance, point size, colours; eight lights; texture coordinates |
| `arithmetic` | zeros, infinities and not-a-numbers as the chip treats them; its reciprocals, powers and lighting operation |
| `finish` | from the chip's pixels, depths and colours to Direct3D's clip space and the outputs of `interface.hpp`; fog factors |
| `flags`, `layout`, `shader`, `constants` | what is in a key, what is in which row of the constant buffer, and the functions of `interface.hpp` |
| `code` | the writer of a shader: values with operators over `spirv/module.hpp` |
| `fetch`, `formats`, `primitives` | arrays, stream and vertices by hand; element types; the ten primitives as lists and strips |

A shader is one block of straight code without branches or variables. A register of a program is the value last written to it, so moves cost nothing.

## What is implemented

**Programs.** MOV, MUL, ADD, MAD, DP3, DPH, DP4, DST, MIN, MAX, SLT, SGE, ARL and MOV, RCP, RCC, RSQ, EXP, LOG, LIT, alone and two in a slot: both read before either writes, the
second one's temporary is R1 then, and the third place to write to, an output or a constant, belongs to one of them. Constants through A0, with zeros outside the 192 rows. Writes to the
constants, seen by the rest of the program, by number and through A0. R12 is the position output and can be read. The fog output takes one component, the first that the mask names. A
program begins at `1EA0` and ends with the slot that says so.

**Fixed function.** Composite matrix and viewport offset; blends of two, three or four matrices with all weights given or the last one computed (modes 1 to 6); normals by the inverse
matrices, normalised on request; eight lights, infinite, local and spot, with range, attenuation, cone and half vector, for an eye near or far; the highlight from the first three of its six
parameters; colours of the material from the vertex, for each of four and for each side; two sides; specular joined to the first colour or apart; texture coordinates from the vertex or by
eye plane, object plane, sphere, normal and reflection, for each component, then a matrix per stage; fog distance from the specular alpha, radial, planar, planar without its sign, or the
vertex; point sizes with their eight parameters.

**The end of both.** x and y cut to 1/16 pixel; w kept between 2^-64 and 2^64 in size; depth divided by the depth buffer's greatest value; colours from 0 to 1, with 1 for what is not a number; six
fog modes; the alpha of the second colour as the control register says.

**Data.** Six element types (bytes as a colour with blue first, bytes, normalised shorts, shorts, floats, 11-11-10 packed) with one to four components, floats also as x, y, w; missing
components are 0, 0, 0, 1; any stride, also 0; both memory objects; ranges; indices, of which each vertex is converted once and nothing between them is read; the stream, where every
attribute begins at a word; vertices by hand, with only the attributes that change within the batch. Fans, quads, quad strips, polygons and loops become lists and strips. A flat primitive has the
vertex that gives its colour in front, which is where Direct3D 11 and Vulkan look: the first or the last one as `9FC` says, always the first of a polygon and the last of a quad.

**Accepted and ignored.**

| | |
|---|---|
| `1E98`, whether a program may write to the constants | it always may, for the rest of its vertex |
| the third fog parameter; the second three of the highlight's; the edge flag | nobody has published what the chip does with them |
| `9CC` without a sphere or reflection mode, light settings without light, materials without light | they change nothing and make no second shader |
| texture coordinate modes that a component does not have (sphere for r and q, normal and reflection for q) | the vertex's coordinate |
| the limits of the two memory objects | the end of RAM is checked instead |

## Missing

- **Quads and polygons drawn as lines** (`38C`, `390`): the lists have the diagonals as edges too. The draw part would have to ask for outlines here.
- **The w-buffer** (`290` bit 16): the depth of a fragment is its w then, which no vertex shader can bring about. The fragment part would write it from the w that the rasteriser gives it, and the
  draw part would not clip by depth. The shaders here write z whatever the bit says.
- **The present value of an attribute after a draw from arrays** is the last vertex's on the console. The state is read-only here, so a program that reads such an attribute in a later
  draw gets what the methods set last.
- **Constants written by a program** end with the vertex. On the console the next one finds them, in an order that depends on which of its units runs which vertex. A program that is run
  once (`1E90`) is the front end's work, and what that writes stays.

## Where it differs from the console

- **Precision.** EXP.z, LOG.z and LIT.z come from tables on the console, exact to about 1/8000; here they are the host's. RCP and RSQ are up to two units in the last place smaller there, and sums and
  products are cut instead of rounded.
- **Products beyond the largest number** become infinite, not the largest number.
- **Outputs that a program never writes** hold what an earlier vertex left there, one of the last six. Here they are 0, 0, 0, 1.
- **The fog factor** is computed for each vertex, and on the console for each pixel. The distance goes along in y of the fog output, for a fragment shader that wants to do the same.
- **A vertex whose w is not a number** is drawn behind the eye, which means not at all; positions that are infinite in x or y are left to the renderer, where the console stops them at the
  end of its range, each axis by itself.
- **The fixed function with half of the constant memory** (`1E94` without bit 2) draws nothing on the console. Here it draws.
- **Point sizes** above 63.875 are held there. The console ignores the method and keeps the size before.
- **Flat quads** are cut along the other diagonal than smooth ones, so that both halves have the vertex that gives the colour. Texture coordinates of a quad that is not plane bend along the
  other line.

Not measured on a console by anybody, as far as we know: the range of a light at exactly its end, and the highlight where its divisor is 0 (here 10000).

## Where the behaviour comes from

nxdk_pgraph_tests (MIT): its results from a console settle what the operations do with zeros, infinities and not-a-numbers, the fog modes, missing components, the smallest w and the cut to
1/16 pixel. nv2a_vsh_cpu (Unlicense, `third_party/`): an interpreter of programs, which the tests compare with. NVIDIA's patent US 6417851: the form of the cone and of the highlight. xemu (LGPL):
which register goes where in the fixed function, read and not copied. Where xemu and the results from the console disagree, as in the fog modes with a bias other than 1.5, the console is followed.
`docs/THIRD_PARTY_XBOX.md` has the commits.

## Tests

`tests/legacy/xbox/gfx`. The shaders run on the CPU, in the interpreter of `spirv_eval.hpp`, and 263 of them go through `spirv-val`. All of it runs in the workflow `legacy-x86`, on Linux x64 and arm64 and
on Windows x64 (`spirv-val` on Linux). No renderer and no game has seen a shader of this part yet.

| | |
|---|---|
| `vertex_decode` | every field of 200,000 slots of random words, and of 18 known ones, against the decoder of nv2a_vsh_cpu |
| `vertex_program` | each operation alone, pairs, A0, written constants and 300 random programs against its interpreter: equal to 1/100,000 of the value, LIT to 1/5000, random programs to 1/500; what a key depends on |
| `vertex_exceptions` | the operations with zeros, infinities, not-a-numbers and numbers near the ends, against the results from the console |
| `vertex_finish` | clip space, 1/16 pixel, w, colours, fog modes against Direct3D's formulas and against four readings from the console, point size |
| `vertex_fixed`, `vertex_lights` | the fixed function against formulas in plain C++ (`test_vertex_formulas.hpp`): colours, coordinates and fog to 1/1000, positions to the 1/16 pixel; small scenes worked out by hand; that each number of the lights, the material, the fog, the points and the matrices reaches the result; every field of the flags through a key |
| `vertex_fetch` | every element type and number of components, both memory objects, ranges, indices near and far, stream, by hand, pages apart, arrays outside RAM |
| `vertex_primitives` | every primitive, smooth and flat by the first and by the last vertex: order, direction and whose colour |
