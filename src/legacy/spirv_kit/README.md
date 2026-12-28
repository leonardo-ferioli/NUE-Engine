# The SPIR-V kit

What the layers that make shaders while a game runs (GX, RSX, GX2) share:

| Header (`include/nue_legacy/spirv_kit/`) | |
|---|---|
| `module.hpp` | writes a module: types and constants without duplicates, one entry point, further functions if wanted |
| `evaluate.hpp` | reads a module, says what is wrong with it, and runs it on the CPU: one invocation, or four pixels side by side |
| `disassemble.hpp` | prints a module, also a damaged one |

A shader translator is tested with them for its **results**, on a machine without a graphics card: translate, load, give inputs, compare outputs. The evaluator is for
tests. It is exact and slow, and a game has no use for it.

```cpp
Evaluator e; std::string error;
CHECK(e.load(words, &error));             // "word 214: OpFAdd: operand 2 (%31) is a vec3 of float, not a vec4 of float"
Invocation pixel;
pixel.inputs[0] = {f(0.5f), f(0.25f)};    // by location: bits of floats, or integers
pixel.buffers[0] = bytes_of(uniforms);    // by binding
pixel.sample = [&](const SampleRequest& r) { return texture_at(r); };
CHECK(e.run(pixel, &error));
CHECK(pixel.outputs[0] == expected && pixel.undefined.empty());
```

The number in a message is the offset of the instruction's first word, the one that `disassemble()` prints in front of each line.

## The files

| Folder | |
|---|---|
| `isa/` | the instructions as tables: number, name, operands, capability. `gen_opcodes.py` makes `opcodes.inc` and `names.inc` from the grammar files of SPIRV-Headers |
| `load/` | words to types, constants, variables, functions and blocks (`program.hpp`); refuses what cannot be read |
| `check/` | refuses what can be read and breaks a rule |
| `run/` | one invocation: `machine.*` goes through the blocks, the other files are the instructions by subject |
| `evaluate.cpp` | the public class, and how four pixels wait for each other |
| `text/` | the disassembler |

## What is checked

- The header, the length and operands of each instruction, the order of a module's parts, ids below the bound, defined once and before their use. Inside functions a value
  has to be defined on every way that leads to its use.
- The types of every operand and result of the instructions below. Constant indices are in range.
- Blocks end. `OpSelectionMerge` and `OpLoopMerge` stand where a choice or a loop is, constructs lie inside one another and are left only through their merge block, a loop
  has one way back that passes its continue target. `OpPhi` names each block that goes there once. No function calls itself.
- Inputs and outputs have a location or are a built-in variable that this kind of shader has, with its type; no component has two owners; integers are `Flat` in a pixel
  shader; every variable that is used is in the entry point's interface. `OriginUpperLeft`, `LocalSize` and `DepthReplacing` are there when they have to be.
- Resources have a set and a binding. Buffers are blocks with offsets and strides, uniform ones as std140 and storage ones as std430 want them (with the vectors where
  Vulkan 1.1 lets them lie).
- Capabilities and extensions of instructions, images, storage classes and built-in variables.

Not checked: capabilities of arrays of images that are indexed at run time; that a compute shader has no outputs with a location; the execution modes of geometry shaders;
decorations without a meaning here; `Aligned` and other operands of a memory access; rules of Vulkan about limits. This is no replacement for `spirv-val`: a module that it
refuses is wrong, one that it accepts has none of the mistakes above.

## What is carried out

Every instruction that `module.hpp` names, but for `OpEmitVertex`, `OpEndPrimitive` and `OpImageTexelPointer`, and every decoration, image operand but `MinLod`, and function of
GLSL.std.450 there. The table of `isa/` has 266 instructions, those of the grammar that a shader may have: 199 are carried out or have nothing to do, 67 are refused by name.
`tests/legacy/spirv_kit/test_known.cpp` goes through the table.

Accepted and without effect: names, lines, `OpSource`; `RelaxedPrecision`, `Invariant`, `NoContraction`, interpolation; `OpControlBarrier` and `OpMemoryBarrier` (one
invocation runs alone); sets named `NonSemantic.*`.

**Not known.** Each of these is refused by its name, with "is not known to the evaluator" (widths and addresses with "the evaluator knows numbers of 32 bits" and "the addressing
model is not Logical"):

| | When |
|---|---|
| `OpEmitVertex`, `OpEndPrimitive` and those with a stream: geometry shaders give nothing | when it is reached |
| `OpImageTexelPointer`: atomic operations on images | when it is reached |
| Subgroups, sparse images, `OpCopyMemorySized`, `OpPtrAccessChain`, `OpCopyLogical`, `OpUConvert`, `OpSConvert`, `OpFConvert`, pointers as numbers | when it is reached |
| `IMix`, `PackDouble2x32`, `UnpackDouble2x32`, `InterpolateAt*` of GLSL.std.450; `MinLod`; `OpImageQueryLod` of a cube | when it is reached |
| `OpSpecConstantOp`, `OpDecorationGroup` and its users, `OpDecorateId`, `OpExecutionModeId`, `OpTypeForwardPointer` | when the module is loaded |
| Push constants, arrays of buffers, tessellation, addresses (`Physical*`), numbers of 8, 16 and 64 bits | when the module is loaded |

A resource is known by its binding alone: the same binding in two descriptor sets is refused. Specialization constants keep the values that the module gives them. When a
module has several entry points, the first one runs.

## Results

Integers wrap at 32 bits. Floats are IEEE singles, rounded to nearest, denormals kept, and no two operations are fused but by `Fma`. Sums (`OpDot`, products of matrices) go from
the first term to the last in singles. Of GLSL.std.450, `FMix`, `SmoothStep`, `Fract` and `Cross` are made of single operations too; curves, roots, powers, `Length`, `Normalize`,
`Reflect`, `Refract` and the matrices are worked out in double precision and rounded once.

A graphics card may be further off. Vulkan ("Precision and Operation of SPIR-V Instructions") allows 2.5 units in the last place to a division, 2 to `InverseSqrt`, 3 + 2|x| to
`Exp` and `Exp2`, 3 to the logarithms outside [0.5, 2], 4096 to `Atan`, and an error of 2^-11 to `Sin` and `Cos`. A test that compares with what a card drew needs a tolerance of
that kind; one that compares two shaders in the evaluator needs none, if both do the same operations.

What SPIR-V leaves open gets the answer that most hardware gives, and a line in `Invocation::undefined`, so that a test can ask for none:

| | Result |
|---|---|
| integers divided by 0 | all bits set |
| a shift by 32 or more | by the low five bits |
| a float that does not fit its integer | the nearest that does; NaN gives 0 |
| a component of a vector that is not there, chosen at run time | 0 |
| a bit field beyond bit 31 | what is there of it |
| `Pow` of a negative number, `Normalize` of a vector of length 0 | NaN |
| the inverse of a matrix that has none | 0 everywhere |
| a derivative where the four pixels did not come together | 0 |

And without a line: variables that were never written, and `OpUndef`, are 0. `Round` rounds halves to even. `FMin`, `FMax` and `FClamp` take the number when the other is NaN.
Reading or writing outside a buffer stops the run and says where, unless `Invocation::robust` is set; then it reads 0 and writes nothing.

**Pixels.** `run_quad()` takes derivatives, and with them the gradients in a `SampleRequest`, from the differences of four pixels: `OpDPdx` is the coarse one. With `run()` they
are 0. After `OpKill` the outputs written until then are still handed over, with `discarded` set. After a demotion the pixel goes on, for its neighbours, and writes no
memory. The evaluator holds no texture: it works out coordinates, level, offsets and the rest, and the caller's function returns the texel.

## Tests

`tests/legacy/spirv_kit`, with `kit.hpp` as their common ground:

| | |
|---|---|
| `test_arithmetic`, `test_vectors`, `test_glsl` | each instruction and function with operands whose result was worked out by hand: signs, overflow, shifts, NaN, infinities, rounding |
| `test_flow` | choices, switches with a fall through, loops with break and continue, `OpPhi`, functions, discard, demotion, the limit of steps |
| `test_memory`, `test_images`, `test_interface`, `test_accepted`, `test_quad` | buffers with arrays and matrices, atomics; every argument of a texture call; locations, components, built-in variables; four pixels |
| `test_rules`, `test_damaged` | modules that are refused, each with its message; and every word of a module replaced in turn by others: none may crash the reader, the evaluator or the disassembler |
| `test_known` | every instruction and function is carried out or refused by its name |
| `test_disassemble` | a module's text, letter by letter |
| `test_kit` | the helpers notice a wrong result |
| `translated/` | nine shaders of Direct3D 11 (`tests/legacy/d3d11x/shaders`), compiled by Microsoft's compiler and translated by `legacy_d3d11x`: all are accepted, and seven run against the same HLSL written again in C++: matrices, loops, a switch, every way to read a texture. Built where that layer is built |

They ran in CI (`legacy-ppc`, run 52410689916): all sixteen programs on Linux x64, Linux ARM64 and Windows x64, and all but `translated/` with this module built alone. For
Android ARM64 the module is compiled and not run.

`translated/` is the only part that does not come from the same hand as the evaluator. Nothing here was compared with `spirv-val` or with a graphics card, and the damaged
modules did not run under a sanitizer: an access outside an array that does no visible harm would have passed.
