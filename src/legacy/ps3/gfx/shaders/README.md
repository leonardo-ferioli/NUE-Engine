# Shaders of the RSX

Vertex and fragment programs of the PlayStation 3's graphics chip become SPIR-V modules that `legacy_d3d11x`'s `Gpu::create_shader` takes. The interface is
`include/nue_legacy/ps3/gfx/shaders.hpp`; its first lines show the calls of a draw in order.

| Folder | What is in it |
| --- | --- |
| `isa/` | One instruction of each kind, decoded: fields, names, what it reads |
| `scan.cpp` | Where a program ends, where its constants lie, which slots of the vertex memory belong to it |
| `text/` | Both kinds of programs as text |
| `emit/` | What both translators write with: vectors, blocks, the uniform buffer, textures, and functions (logarithm, root, power, half) with the values the RSX gives |
| `vertex/` | `flow` finds choices, loops and subroutines in the branches; `control` writes them; `operands`, `operations`; `interface` is attributes and outputs |
| `fragment/` | `registers` (whole and half ones over each other), `control`, `operands`, `operations`, `pack`, `textures`, `inputs`, `epilogue` |
| `state/` | Keys and uniforms from the registers |

## Vertex programs

All 25 vector and 20 scalar operations, both units of an instruction reading before either writes; condition registers with their masks; address registers (ARL, ARR, ARA,
PSH, POP), indexed constants and indexed attributes; TXL; jumps, calls, returns, and the branches on the bits of `0x1FF8`.

Forward branches, `else` parts, loops with breaks and subroutines come out as SPIR-V's own choices, loops and functions. A program with anything else (a jump into a loop, a
routine that calls itself, a branch by an address register) becomes a `switch` over its straight stretches inside a loop, with a stack of eight returns.

Attributes come from the host's vertex fetch as floats, or as raw words that the shader turns round and decodes: all seven formats of the RSX. The position goes from the
console's clip space, through its viewport registers, to Direct3D's. The six planes are clip distances, or two varyings for hosts without them. All outputs that `0x1FF4`
leaves out are (0, 0, 0, 1).

## Fragment programs

Every operation except the two below. Registers that a program uses in one width are plain variables; one that is used in both, or holds packed bits, is four words.
Constants stay out of the code: two programs that differ in them have the same key, and `read_fragment_constants` puts them behind the uniforms.

Around the program, as the key says: colour registers and depth by `0x1D60`; colours of the back side, flat colours; fog; point sprites; coordinates of two components and
centroids; `WPOS` in the console's pixels; alpha test; planes; sRGB on the way out. For a texture unit: dimension, depth comparison, coordinates in texels, the remap word,
gamma and 2x - 1 on the texel, pixels dropped for alpha 0, and depth textures read as four bytes. A dropped pixel runs to the end of the program, so that its neighbours'
derivatives are right.

## What stops a translation

`Translated::error` then names the instruction and its slot; nothing is skipped silently.

- Operations with no name in either set, `BEMLUM` and `TIMESWTEX` (no document says what they do), result scale 4, source precisions 6 and 7, source types without a name, input 15.
- Fragment branches that do not nest, `LOOP` and `REP` with a condition, a routine that calls itself (the vertex side does that), the end bit on a branch,
  packing into a half register.
- A depth comparison in a texture of three dimensions; vertex output registers above 15.

Unknown values in the registers (fog mode, alpha function, set of targets) make `read_key` return false, with one line in the log for each value; the key then has no fog, no test, one
target.

## Where it differs from the console, or nobody knows

- `MIN` and `MAX` of a number and a NaN give the number. The hardware may not.
- `RSQ` of 0 is 2^63 in vertex programs, where the specification has infinity: `x * RSQ(x * x)` then is 0 for 0, which normalising code leans on. Fragment programs give infinity.
- A half register cuts the mantissa after ten bits; whether the hardware rounds is not known. Very small numbers keep more bits than a half has.
- The fixed-point precisions clamp to [-2, 2] and [-1, 1] but keep their fractions.
- `PK4` adds 128, as the NV_fragment_program specification does. `RFL` takes the axis first, as there.
- `TXB` and `TXL` take the bias or level from the x of their second source, as PSL1GHT's compiler encodes them.
- A comparison in a cube takes the reference from w.
- `DDX` and `DDY` give all four components; the console gives two. Differences are between the host's pixels.
- z and w of a point sprite's coordinate are (1, 0), and of a coordinate with two components (0, w).
- Fog modes `0x802` to `0x804` are the ones with the distance's absolute value.
- Bit 16 of the remap word (the order of two-component textures) is left to whoever uploads the texture.
- `CAL` in a vertex program (operation 10) is taken as a call to the address in the instruction, like `CLI`.
- When both units of a vertex instruction could set the condition register, the vector one does, unless only the scalar one has no destination.

## Tests

`tests/legacy/ps3/gfx/test_shaders_*.cpp` assemble programs with `rsx_asm.hpp` (classes `VertexCode` and `FragmentCode`), which has its own encoder, translate them and run the module with `spirv_kit`'s evaluator,
which also checks every module's structure. They compare each operation with the same thing in C++, and cover swizzles and masks, both units in one slot, conditions, loops with
breaks, subroutines, tangled branches, attribute formats, outputs, planes, register halves, precisions, packing, texture lookups, inputs, fog, alpha test, sRGB, constants
patched in memory, what stops a translation, and one draw from registers to a colour.

They pass in CI on Linux x64 and ARM64 and on Windows x64; for Android ARM64 the module is only compiled.

No program of a game was at hand and no graphics card has run one of these modules: the tests show that the modules are valid and do what this file says, not that the console does.
