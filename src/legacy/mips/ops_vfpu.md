# The PSP's own instructions and its vector unit

Part of [the recompiler of the MIPS consoles](README.md): the groups `emit_allegrex` ([emit/allegrex.cpp](emit/allegrex.cpp)) and `emit_vfpu` (`emit/vfpu*.cpp`), and what their text calls at run time:
[ops/allegrex.hpp](../../../include/nue_legacy/mips/ops/allegrex.hpp) and [ops/vfpu.hpp](../../../include/nue_legacy/mips/ops/vfpu.hpp). The interpreter calls the same functions.

| File | What |
|---|---|
| `emit/allegrex.cpp`, `ops/allegrex.hpp` | bit fields, rotations, orders of bytes and bits, counts, minimum and maximum, multiply and add |
| `emit/vfpu.cpp`, `vfpu.hpp` | opcodes to groups, `bvf` and `bvt`, how a register becomes text, whether a function chooses a rounding mode |
| `emit/vfpu_prefix.cpp` | which prefixes are in force at an instruction, and whether a `vpfx*` is folded |
| `emit/vfpu_vector.cpp`, `vfpu_matrix.cpp`, `vfpu_memory.cpp` | which bits choose an instruction, its sizes, its operands |
| `ops/vfpu_lanes.hpp` | register numbers to elements of `ctx.v`, reading and writing up to four of them |
| `ops/vfpu_prefix.hpp` | what a prefix does to an operand and to a result; `take_prefix`, for those that wait in the control registers |
| `ops/vfpu_arithmetic.hpp` | sums, products, quotients, the dot product, order, and the instructions made of them |
| `ops/vfpu_compare.hpp`, `vfpu_convert.hpp`, `vfpu_functions.hpp`, `vfpu_matrix.hpp`, `vfpu_random.hpp`, `vfpu_control.hpp`, `vfpu_memory.hpp` | by subject |

## What it covers

Every word that the decoder's table for this processor (rabbitizer, `r4000allegrex`, 294 instructions) takes for one of its own has a translation, but three. `nue_test_legacy_mips_vfpu_emit` asks for all of them.

| | Instructions |
|---|---|
| whole numbers | `ext ins seb seh wsbh wsbw bitrev rotr rotrv clz clo max min madd maddu msub msubu` (`srl`, `srlv`: `emit/integer.cpp`) |
| moves | `lv.s sv.s lv.q sv.q lvl.q lvr.q svl.q svr.q mfv mtv mfvc mtvc vmfvc vmtvc`, `vsync2` (`mfvc` of a register that does not exist: the processor waits for the unit) |
| lane by lane | `vadd vsub vmul vdiv vscl vmin vmax vmov vabs vneg vsat0 vsat1 vocp vsocp vsgn vscmp vsge vslt`, `vbfy1 vbfy2 vsrt1 vsrt2 vsrt3 vsrt4` |
| to one number | `vdot vhdp vdet vfad vavg`, `vcrs vcrsp vqmul` |
| functions | `vrcp vrsq vsqrt vexp2 vlog2 vsin vcos vasin vnrcp vnsin vrexp2 vrot` |
| matrices | `vmmul vmscl vmmov vmidt vmzero vmone vtfm2 vtfm3 vtfm4 vhtfm2 vhtfm3 vhtfm4` |
| conversions | `vf2in vf2iz vf2iu vf2id vi2f vf2h vh2f vuc2ifs vc2i vus2i vs2i vi2uc vi2c vi2us vi2s vt4444 vt5551 vt5650 vsbz vlgb vsbn vwbn` |
| constants, conditions, random numbers | `vzero vone vidt vcst viim vfim`, `vcmp vcmovt vcmovf bvf bvt bvfl bvtl`, `vrnds vrndi vrndf1 vrndf2` |
| prefixes | `vpfxs vpfxt vpfxd`; `vsync` and `vflush` use them up, `vnop` does nothing |

Accepted and without effect: the form of `sv.q` that writes past the cache is a plain store; `mtvc` and `vmtvc` to registers 5, 6, 7 and beyond 15.

Not translated, and reported by the tool: `halt`, `mfic`, `mtic` (the decoder calls them `sleep`, `mfie`, `mtie`). They stop the processor and mask interrupts. Only the kernel may run them; programs reach them through imported
functions (`sceKernelCpuSuspendIntr`).

Sizes that the table does not have (`vdot.s`, `vmmul.s`, `vcrsp.p`, `vuc2ifs.p`) are no instructions for the decoder. The console does something with some of them; no compiler or assembler writes them.

## What the text looks like

One statement, with the elements of the register file as constants. No register number is taken apart while the game runs.

```
vadd.t  C100, C200, R301      ops::vfpu::put(ctx, ops::vfpu::vadd(3, ops::vfpu::get(ctx, 32, 33, 34), ops::vfpu::get(ctx, 49, 53, 57)), 16, 17, 18);
vpfxs   [-x, y, 1, |w|]       (nothing)
vmul.q  C000, C010, C020      ops::vfpu::put(ctx, ops::vfpu::vmul(4, ops::vfpu::get(ctx, 4, 5, 6, 7), ops::vfpu::get(ctx, 8, 9, 10, 11), ops::vfpu::Prefix{0x148D4u, 0xE4u, 0x0u}), 0, 1, 2, 3);
```

A result is worked out before any of it is written, so registers may overlap. `S<matrix><column><row>` is `ctx.v[matrix * 16 + column * 4 + row]`, so a column lies together in memory and is loaded and stored whole.

### Prefixes

- A `vpfx*` whose user follows in the same straight piece of code writes nothing; its value becomes a constant of the user, and the compiler makes a shuffle of it. "Straight": no label, hook, branch, jump or call between them,
  and nothing that shows the control registers to somebody (`mfvc`, `mtvc`, `vmfvc`, `vmtvc` of registers 128 to 130, `syscall`, `break`, traps, `add` and the others that can overflow, coprocessor 0).
- Everywhere else it goes to `ctx.vfpu_control[0 .. 2]`, and the user takes it from there (`take_prefix`).
- Behind an instruction that uses prefixes none is left. So only the first one after a label, a call or the start of a function looks into the control registers; that costs three loads and three stores.
- Loads and stores, moves and `vnop` leave a prefix waiting, and `lv.q` writes all its lanes whatever `vpfxd` says.

What each instruction does with prefixes, beyond reading `s` and `t` and writing through `d`:

| Instructions | |
|---|---|
| `vadd vsub vmul vmin vmax vscmp vsge vslt vocp vsgn vlgb vwbn` | a lane that asks for one beyond the operand's size gives 0 |
| `vdiv`, the functions of one number | they work lane after lane: only the last lane sees the prefixes, and takes from each what it says for the first one. `vnrcp vnsin vrexp2` do not hear the bit that negates |
| `vdot vhdp vdet vfad vavg`, `vf2h vi2uc vi2c vi2us vi2s vt*` | the prefix sees four lanes; those that the operand does not have are 0, but can be made constants |
| `vneg vabs vocp vsocp vbfy* vsrt* vcrs vcrsp vqmul vhdp vfad vavg vsgn vzero vone vidt` | they are made of the prefixes themselves (a sign, an order of lanes, a constant), so one before them changes those: `vfad` with `vpfxt [|x|, ...]` adds thirds |
| `vscl vmscl` | `t` is read in the lane that is the row of its register, for all lanes: a constant depends on it |
| `vmmul` | only the last number of the matrix sees them. `vmscl vmmov`: the last vector. `vtfm* vhtfm* vcrsp vqmul`: the last number, and `d` for it alone |
| `vmidt vmzero vmone` | the constants of the last vector go through `s`; `d` can keep lanes of it. A `d` that clamps stops the console and is left out here |
| `vrot` | `s` is for the sine, `d` leaves the cosine alone |
| `vsat1 vsocp vf2i* vsge vslt` | `d` keeps lanes but does not clamp |
| `vrndi vrndf1 vrndf2` | `d` is for the last lane alone |

### Who makes a context

The control registers do not start at zero: a thread of the PSP needs `ops::vfpu::reset_control(ctx)` before its first instruction, or `vpfxs` is in force with "x, x, x, x". Machines that keep the unit's state of a thread
without the attribute for it need not save `v` and `vfpu_control`.

## Where it differs from the console

- **Functions.** The console has one circuit for all of them: 128 pieces of the function, a parabola in each, 22 bits of result, the rest cut off. Its tables have been published only under the GPL and are not here. Results of
  this unit against those that PPSSPP documents, 100000 random arguments each:

  | | How | Same bits | At worst |
  |---|---|---|---|
  | `vrcp`, `vsqrt`, `vrsq`, `vexp2` | the host's function in double precision, cut off at 22 bits | 86, 87, 82, 84 % | 1 step of 22 bits |
  | `vsin`, `vcos` | parabolas too, laid through the sine's values at the begin, the middle and the end of each piece | 90 % | 1 step |
  | `vasin` | the same; near 1 the console's table is too narrow for the bend and its results are up to a fiftieth of a quarter turn too large, and so are these | 85 % | 1 step |
  | `vlog2` | the same, with the coarse steps that the console has beyond 4 and below 1 | 84 % from 1 to 4, 52 % above, 63 % below | 2 steps |

  They are the same on every host and in every rounding mode. A game that replays recorded input, or keeps two consoles together by calculating the same on both, would notice. The bits of the console can be had by whoever measures
  the coefficients: `Curve` in `ops/vfpu_functions.hpp` is the place for them.
- **Dot products** (`vdot vhdp vdet vfad vavg vcrsp vqmul vmmul vtfm*`) follow the unit step by step in whole numbers: products with two bits more than a single has, cut off where they are aligned, added exactly, rounded once. That
  is what PPSSPP describes as measured; it costs about 25 cycles of the host each.
- **Numbers without a leading 1** count as 0 and are never made, and a NaN that the unit makes is 0x7F800001. For `vmul`, `vdiv` and the dot product this is as described; for `vadd` and `vsub` the sign of the NaN is a guess
  (that of the first operand that is one).
- **Rounding.** The unit has no register for a mode, and here it rounds to the nearest whatever coprocessor 1 is set to: in a function with a `ctc1` to register 31 the operations that round are wrapped in a `Nearest`. A function without one that is
  called while another mode is set rounds sums, products and quotients in that mode.
- **Addresses.** `lv.q` and `sv.q` at an address that is not a multiple of 16 raise an exception on the console; here they reach the 16 bytes that the address lies in.
- **Random numbers** follow the three generators that PPSSPP describes. Its authors call one step (how the carry is made) a guess that agrees with all their data.
- **Quads and 4x4 matrices with bit 6 set** (`C002`, `M002`) begin in the third place and go round, as in PPSSPP. ghidra-allegrex says that they behave like `C000`.
- `vcst` 4 (2 / root pi) is 0x3F906EBB, the nearest number; PPSSPP has the one below.
- **Time.** Each instruction counts as one cycle (`emit/flow_cost.cpp`), also those that take the unit longer. Nothing is known here of a branch directly behind its `vcmp`: it sees the new condition.

## Tests

| Test (`nue_test_legacy_mips_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `allegrex` | thirteen bit fields, every rotation beside the shift with the same function code, orders, counts, the four that add to `hi` and `lo`, `$0` as destination | bits counted one by one; products made of 16-bit halves |
| `vfpu` | every instruction that calculates, in every size: 459 functions, 60 to 160 sets of operands each (edges, whole numbers, any bits), with prefixes that only the running program knows, three sets of folded ones, rows for columns and the result over its operand; the same in the other three rounding modes for what works in whole numbers | [vfpu_reference.hpp](../../../tests/legacy/mips/vfpu_reference.hpp), a second description of the unit written in another way: prefixes as fields instead of rewritten words, double precision instead of flags on singles, `floor` instead of shifts. The rules themselves are read from PPSSPP's comments, which cite a console |
| `vfpu_flow` | a prefix at a label, through a loop, into a call and out of one, set and used in slots, behind likely branches, seen and changed by the host; all 128 registers in memory and in general registers, all 64 quads, the halves of a quad at every place; the control registers; the four branches on all 64 conditions; results over their operands; matrices; random numbers; rounding while coprocessor 1 has another mode | worked out by hand; matrices by plain loops; the random numbers by a program of a few lines written from the description of the generators |
| `vfpu_ops` | register numbers against their names; numbers, half floats, colours, constants; the dot product's rounding; how far the functions are from the mathematics, and their edges | definitions; the names from the pictures of ghidra-allegrex |
| `vfpu_emit` | no word of the table without a translation; the assembler of the tests, the decoder and `elements()` agree on names; the text; which prefixes are folded, and on 300 pieces of code at random that nothing is lost between those who set them and those who use them | rabbitizer's tables |

All five run in CI on Linux (x64 and ARM64) and Windows, with the same expected bits; for Android the generated code is not compiled, only the headers.

Not checked against a console: hrydgard/pspautotests has recordings of nearly all of this (`tests/cpu/vfpu`), but no licence.

## Origin

| What | From | Licence |
|---|---|---|
| the numbering of registers (`elements()` in `ops/vfpu_lanes.hpp`, the names in `test_vfpu_ops.cpp`) | [kotcrab/ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) `4e46aa146a6e8fc3369cf4a7e4053f3ea5b05a1d`, `data/languages/allegrexVfpuBase.sinc`: the rule read from its pictures and tables, written again | Apache-2.0: [licenses/kotcrab__ghidra-allegrex.txt](licenses/kotcrab__ghidra-allegrex.txt) |
| which bits choose an instruction | rabbitizer's tables, which the decoder uses ([docs/THIRD_PARTY_MIPS.md](../../../docs/THIRD_PARTY_MIPS.md)) | MIT |
| behaviour: what prefixes do to each instruction, numbers, edges, the shape of the circuit behind the functions, the dot product, the generators of the random numbers | read in [hrydgard/ppsspp](https://github.com/hrydgard/ppsspp) `29f0a23d470b160606fe0c25f0f663baa3b8d226`, `Core/MIPS/InterpreterVFPU.cpp`, `MIPSVFPUUtils.cpp`. No code and no table of it is here: written from the description, the coefficients worked out from the functions themselves | GPL-2.0-or-later: read only |
| the emitter and the operations | NUE's own. [sp00nznet/psprecomp](https://github.com/sp00nznet/psprecomp) `14749c1f` (`src/vfpu.c`) and [TeamGDB/PortableKit](https://github.com/TeamGDB/PortableKit) `33800c40` (`allegrex_context.hpp`), both MIT, were read beside it; nothing was taken. sp00nznet's `vtfm` goes through the matrix the other way than the console | |
