# The console's shaders

The Wii U's graphics processor (AMD's R700 generation, "Latte") runs microcode that each game brings compiled. This folder takes it apart, prints it, and writes the same program
as a SPIR-V module. The interface is `include/nue_legacy/wiiu/gfx/shaders.hpp`.

```cpp
ShaderKey key;                              // the program's words, and the registers that change what it means
trim(key);                                  // what this program does not look at is cleared
Translated t = translate(key);              // t.error, or t.shader.spirv and what to bind where
std::string text = disassemble(key.code);   // also of a program that cannot be translated, or is damaged
```

| Folder | |
|---|---|
| `microcode/` | words to instructions (`program.hpp`): control flow, clauses of arithmetic with their groups and literals, clauses of fetches; and the text of all of it |
| `fetch/` | fetch shaders: written as `GX2InitFetchShaderEx` writes them, read back as a vertex layout; the vertex formats |
| `spirv/` | the translation. `translator.hpp` lists what is in each file |
| `third_party/` | the table of instructions from Mesa, and the licences of what was brought in (`docs/THIRD_PARTY_WIIU.md`) |

## How a program becomes a module

- **Registers are 32-bit words**, a variable for each channel that is used. An instruction decides whether they are a float. A program that indexes its registers reads and writes
  them through a function with a `switch`; reading outside of the program's registers gives R0, writing there does nothing.
- **A group reads everything before it writes anything.** Its results go to PV and PS too, whether or not a register takes them.
- **Each pixel runs alone.** Its bit of the active mask is a variable, clauses are inside of an `if` on it, the stack of masks has a variable for each level. Where the bit is
  known to be 1 there is no `if`.
- **Loops** test their counter and "is anybody left" at the top. A break inside of any depth of conditions leaves the loop at once.
- **Subroutines** are written out where they are called. A jump is taken on boolean constants only; one that follows a test says no more than "nobody is left" and has no code.
- **Discarded pixels** go on to the end, so that their neighbours get their differences, and are thrown away there.
- **Exports** are kept until the end: they may come in parts, and what happens to them depends on all of them.
- **A geometry program** is a geometry shader. The first ring is the interface between the stages, the second an array inside of the shader, and the program that copies vertices
  from there to the exports is written out at each `EMIT_VERTEX`.
- **Stream-out** is a compute shader: the vertex program again, one invocation for each vertex, 64 in a group.

## Instructions

"Yes": translated, with results that a test in CI compares with a reference.

| Control flow | |
|---|---|
| `NOP`, `TEX`, `VTX`, `VTX_TC`, `CALL_FS`, `JUMP`, `POP_JUMP`, `PUSH`, `POP`, `POP_PUSH`, `ELSE`, `LOOP_START`, `LOOP_START_DX10`, `LOOP_START_NO_AL`, `LOOP_END`, `LOOP_BREAK`, `LOOP_CONTINUE`, `CALL`, `RETURN`, `KILL`, `END_PROGRAM` | yes |
| `WAIT_ACK`, and the clauses that wait for an answer (`TEX_ACK`, `VTX_ACK`, `VTX_TC_ACK`) | there is nothing to wait for: taken as `NOP` and as the plain forms |
| `EMIT_VERTEX`, `EMIT_CUT_VERTEX`, `CUT_VERTEX` | yes, as far as one vertex goes: the evaluator has nowhere to put several |
| `ALU`, `ALU_PUSH_BEFORE`, `ALU_POP_AFTER`, `ALU_POP2_AFTER`, `ALU_CONTINUE`, `ALU_BREAK`, `ALU_ELSE_AFTER` | yes |
| `EXPORT`, `EXPORT_DONE` | yes |
| `MEM_STREAM0` to `3`, `MEM_RING` | yes, writing with and without an index |
| `MEM_SCRATCH` | yes, writing and reading, with and without an index: an array of the module, up to 1024 vec4s |
| `PUSH_ELSE`, `POP_PUSH_ELSE` | **missing**: the translation stops. AMD's manual does not say which level of the stack the ELSE looks at |
| `MEM_REDUCTION`, `MEM_EXPORT` | **missing**: the translation stops. They are memory that threads share |
| Barriers, whole-quad mode, valid-pixel mode | read and ignored: a graphics card does this by itself |

| Arithmetic | |
|---|---|
| `ADD` `MUL` `MUL_IEEE` `MAX` `MIN` `MAX_DX10` `MIN_DX10` `FRACT` `TRUNC` `CEIL` `RNDNE` `FLOOR` `MOV` | yes |
| `SETE` `SETGT` `SETGE` `SETNE`, their `_DX10`, `_INT` and `_UINT` forms | yes |
| `PRED_SETxx`, `_INT`, `_UINT`, `_PUSH`, `PRED_SET_INV` `_POP` `_CLR` `_RESTORE` | yes |
| `KILLxx`, `_INT`, `_UINT` | yes |
| `AND_INT` `OR_INT` `XOR_INT` `NOT_INT` `ADD_INT` `SUB_INT` `MAX_INT` `MIN_INT` `MAX_UINT` `MIN_UINT` `LSHL_INT` `LSHR_INT` `ASHR_INT` | yes |
| `MULLO_INT` `MULHI_INT` `MULLO_UINT` `MULHI_UINT` `RECIP_UINT` | yes |
| `EXP_IEEE` `LOG_IEEE` `LOG_CLAMPED` `RECIP_IEEE` `RECIP_CLAMPED` `RECIP_FF` `RECIPSQRT_IEEE` `RECIPSQRT_CLAMPED` `RECIPSQRT_FF` `SQRT_IEEE` `SIN` `COS` | yes, within 1e-5 or 1e-6; the ends (0, infinity, NaN) exactly |
| `FLT_TO_INT` `FLT_TO_UINT` `INT_TO_FLT` `UINT_TO_FLT` | yes |
| `DOT4` `DOT4_IEEE` `CUBE` `MAX4` | yes. A group that has them in fewer than four units stops the translation |
| `MULADD` `MULADD_IEEE` `MUL_LIT` with `_M2` `_M4` `_D2`, `CNDE` `CNDGT` `CNDGE` and their `_INT` forms | yes |
| `MOVA` `MOVA_FLOOR` `MOVA_INT` | yes. What does not fit -256 to 255 becomes -256 |
| Numbers of 64 bits (`ADD_64`, `MUL_64`, `MULADD_64`, `LDEXP_64`, `FREXP_64`, `FRACT_64`, `FLT32_TO_FLT64`, `FLT64_TO_FLT32`, `PRED_SETxx_64`) | **missing**: the translation stops |
| `RECIP_INT`, `MOVA_GPR_INT` | **missing**: the translation stops. What they give is not described |
| Operands: registers, two windows of uniform blocks, uniform registers, 0, 1, 1 and -1 as integers, 0.5, literals, PV, PS; sign, absolute; an index from AR or the loop | yes |
| Operands indexed across threads (`INDEX_GLOBAL`), constants of another stage (`ALT_CONST`) | **missing**: the translation stops |

| Fetches | |
|---|---|
| `SAMPLE` and its fifteen variants (`L`, `LB`, `LZ`, `G`, `C`) | yes, of 1D, 2D, 3D, cube, 1D array, 2D array. Comparing with a level (`C_L`, `C_LB`) stops with three coordinates: they lie where the reference is |
| `LD` | yes, of all kinds but the cube, with a level or a sample |
| `FETCH4` | yes, of 2D, 2D array, cube: the first component of four texels, in the console's order |
| `GET_TEXTURE_RESINFO`, `GET_NUMBER_OF_SAMPLES`, `GET_COMP_TEX_LOD`, `GET_GRADIENTS_H`, `GET_GRADIENTS_V`, `SET_GRADIENTS_H`, `SET_GRADIENTS_V`, `KEEP_GRADIENTS` | yes |
| Offsets in half texels, coordinates in texels, the bias of the instruction | yes |
| `VTX_FETCH` from a uniform block, from a ring | yes |
| `VTX_FETCH` from an attribute buffer inside of a program | **missing**: the translation stops. Only the fetch shader reads those |
| `MEM` | yes, of the scratch buffer. **Missing**: the reduction buffer, what `MEM_EXPORT` writes, data that threads share |
| `GET_LERP`, `PASS`, `SET_CUBEMAP_INDEX` | **missing**: the translation stops |

Registers that are carried out: `SPI_VS_OUT_ID`, `SPI_PS_INPUT_CNTL`, `SPI_PS_IN_CONTROL`, `SPI_INTERP_CONTROL_0` (flat, centroid, without perspective, for each sample, points), `CB_SHADER_MASK`,
`CB_COLOR_CONTROL` (one colour for all targets), `SX_ALPHA_TEST_CONTROL`, `DB_SHADER_CONTROL` (depth, samples), `PA_CL_VS_OUT_CNTL` (size of a point, distances to clip and cull;
layer and viewport from a geometry program), `PA_CL_CLIP_CNTL` (either clip space), `VGT_INSTANCE_STEP_RATE`. These stop the translation: the stencil from a program, vertices that are
thrown away by a flag, layer or viewport from a vertex program, the number of a pixel (`GEN_INDEX_PIX`), a position in whole numbers, stream-out behind a geometry program.

## What the renderer does

- **Bindings** begin at `TranslateOptions::first_binding` and have no gaps: constants, textures, samplers, buffers. `Translated` says what each one is. A block of constants that is
  larger than `max_uniform_range` is a storage buffer.
- **Uniform blocks** are bound as they lie in the game's memory: GX2 has them turned to little-endian there. The 256 **uniform registers** are one buffer. **`LayerConstants`** holds
  what changes from draw to draw without a new program: boolean and loop constants, the reference of the alpha test, the base vertex.
- **Vertex buffers** too are bound as they are. The input layout has whole numbers; the program turns the bytes round and makes the numbers. A format with three components of 8 or 16
  bits asks for four, so that a buffer needs one component more behind the last vertex, or a card that gives 0 there.
- **Textures**: the kind and the type of number in the key have to be those of the texture. Which component is which (`SQ_TEX_RESOURCE` `DST_SEL`) belongs to the texture's view.
- **Clip space** comes out as Direct3D has it, y up, z from 0 to w. A Vulkan renderer turns the viewport round.
- **Rectangles and quads** are made into triangles before the draw, also for stream-out, whose index buffer lists each vertex of each separate primitive.
- **Blending** with a second source, alpha to coverage, the logic operation, the six planes of the user (`PA_CL_UCP`), the edge flag: state, not shaders. None of them is in here.

## Where it differs from the console

| | Here | On the console |
|---|---|---|
| `SIN`, `COS`, `EXP`, `LOG`, `RECIP`, `RECIPSQRT` | the graphics card's precision | tables with their own last bits |
| `RECIP_UINT` | the exact quotient 0xFFFFFFFF / x | the same to within one step, as far as is known |
| `MIN`, `MAX` with a NaN | the comparison that AMD's manual writes | not measured |
| Numbers too small for a normal float | the graphics card's rule | kept or 0, by `SQ_PGM_RESOURCES`: not read |
| Results of `PRED_SETxx` in a register | 0 when it passes, 1 when it does not, as in AMD's manual | not measured |
| `SAMPLE` in a condition that only some pixels of four take | what the card gives for the level | the level from all four pixels |
| The level that `GET_TEXTURE_RESINFO` is asked for | x of the coordinates | not described; the compiler writes the same number to all four |
| A constant that is outside of its window or block | 0x7FFFFFFF, or 0 for a fetch | the manual says so for registers; blocks end where the game says |
| Uniform blocks indexed at run time | up to 64 KiB | up to `SQ_ALU_CONST_BUFFER_SIZE`; the renderer binds what there is |

What AMD's manual does not say was looked up in decaf-emu (GPL) and Cemu (MPL); both were read for behaviour and nothing of them is in here.

## Tests

`tests/legacy/wiiu/gfx/test_shaders_*.cpp`. Programs are written with the assembler `latte_asm.hpp`, translated, and run by the evaluator of the SPIR-V kit; no game is needed.

| Test | |
|---|---|
| `decode` | every field of every word, as text and as numbers; units of a group; literals; broken programs |
| `fetch` | the twenty attribute types with six number types, written and read back; more than sixteen attributes; step rates; layouts by hand; programs that are none |
| `alu` | each operation over zeros of both signs, infinities, NaN and the ends of the integers, against its description in C++ |
| `groups` | reading before writing, PV and PS, modifiers, reductions, faces of a cube, predicates, indexed registers and constants, windows, literals |
| `flow` | conditions in conditions, the stack, breaks and continues inside of them, loops in loops, jumps, subroutines that return early, discarded pixels, broken flow |
| `textures` | what is asked of a texture of each kind and what comes back; a direction through `CUBE`, the division and `SAMPLE`; sizes; four pixels side by side |
| `vertex` | every attribute type from the game's bytes; attributes at odd places; numbers of vertex and instance; blocks read as buffers; clip space, points, distances |
| `pixel` | colours by target and number, the alpha test, depth, samples, position, side, points |
| `link` | a vertex and a pixel program that know each other by semantics only; `trim()`: the same picture, and one key for states that do not matter |
| `scratch` | registers put away and taken back, an array filled in a loop, places behind its end, both ways to read |
| `stream` | vertices to memory, with and without indices, at any stride; both rings and a geometry program, vertex by vertex |
| `damaged` | programs cut off at each word, with each bit turned, noise, registers of random bits: a reason, or a module that the evaluator accepts |

All of them run in CI (workflow `legacy-ppc`) on Linux x64, Linux ARM64 and Windows x64; for Android ARM64 the module is compiled only. What the tables above call "yes" is
tested there, and `test_shaders_alu.cpp` checks that its comparison can fail. The evaluator cannot show three things, so that of them only the module is checked: how a parameter is
interpolated (centroid, for each sample, without perspective), `GET_COMP_TEX_LOD` of a cube, several vertices from one run of a geometry program.

They compare with the description, not with a console: a rule that is described wrongly is wrong in both. No graphics card has run these modules, and no game's program was
translated.
