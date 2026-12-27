# The Emotion Engine's floating point, and vector unit 0 in macro mode

Part of [the recompiler of the MIPS consoles](../../../src/legacy/mips/README.md): the groups `emit_fpu_r5900` (`src/legacy/mips/emit/fpu_r5900.cpp`) and `emit_vu0` (`src/legacy/mips/emit/vu0*.cpp`), and what their text
calls at run time: [ops/ee_float.hpp](../../../include/nue_legacy/mips/ops/ee_float.hpp), the numbers, and [ops/vu0.hpp](../../../include/nue_legacy/mips/ops/vu0.hpp), four of them at a time. `ops/ee_float.hpp` knows
no context: the vector units (`ps2/vu`) calculate with it too.

## What it covers

Every instruction that the processor's table has for coprocessors 1 and 2: `nue_test_legacy_mips_ee_float_emit` asks for every format, function and index, and each word that the decoder takes for one of them has a
translation.

| | Instructions |
|---|---|
| coprocessor 1, singles | `add sub mul div sqrt rsqrt abs mov neg max min`, `madd msub`, to the accumulator `adda suba mula madda msuba`, `c.f c.eq c.lt c.le`, `cvt.w.s cvt.s.w` |
| coprocessor 1, moves | `mfc1 mtc1 cfc1 ctc1 lwc1 swc1`; `bc1f bc1t bc1fl bc1tl` are `emit/fpu_condition.cpp`'s |
| coprocessor 2, moves | `qmfc2 qmtc2 cfc2 ctc2`, with `.i` and without, `lqc2 sqc2`, `bc2f bc2t bc2fl bc2tl` |
| sums and products | `vadd vsub vmul vmadd vmsub` with a vector, one lane, Q or I, to a register or to the accumulator, `vopmula vopmsub`: 70 and 2 |
| order, conversions, lanes | `vmax* vmini*`, `vitof0/4/12/15 vftoi0/4/12/15`, `vabs vmove vmr32 vmfir vmtir`, `vclipw` |
| the divider, random numbers | `vdiv vsqrt vrsqrt vwaitq`, `vrinit vrxor vrnext vrget` |
| whole numbers, memory, programs | `viadd visub viaddi viand vior`, `vlqi vlqd vsqi vsqd vilwr viswr`, `vcallms vcallmsr`, `vnop` |

Accepted and without effect: `vnop`, `vwaitq` (Q is there at once), `ctc1` to anything but register 31, `ctc2` to registers that cannot be written (0, 17, 26, 29) or are reserved (19, 23, 24, 25, 30).

The decoder also takes words for instructions of coprocessor 1 that this processor does not have (its table goes on into the VR4300's): doubles, `dmfc1`, `dmtc1`, `round.w.s` and its family, `cvt.l.s`, twelve of the
sixteen comparisons. They have no translation and are reported.

Missing: `viswr` with more than one lane at a time. The vector unit has it; the decoder's table has only the four forms with one lane, and calls the others no instructions. `ops::vu0::iswr` and the emitter would take them.

### Numbers

What makes this processor different is at the head of `ops/ee_float.hpp`: no NaN and no infinity, 0x7FFFFFFF as the largest number, and operations that are cut off in the way their circuits are built. All of it is
calculated with whole numbers, so x64 and ARM64 give the same bits in any rounding mode. The multiplier's lost carry is looked for only where it can be seen in the result (one product in 256); the divider is followed
digit by digit, which takes about 25 steps of a dozen operations for each quotient and each root.

### Flags

- `fcr31`: causes O and U are those of the last sum or product, I and D those of the last division; the bits that stay add up. The product inside a `madd` that is too small only sets the bit that stays.
- MAC and status work the same way for each lane that is written; the other lanes have none. A result that goes to `vf0` has its flags all the same.
- Working out MAC and bits 0 to 3 of status is left out where nobody can read them: `emit/vu0_flags.cpp` follows the program from each sum to the next one, along branches, their slots and jump tables, and stops at
  `cfc2`, at whatever leaves the function and at whatever goes to the host. The bits of status that stay, the clip flags and what the accumulator remembers are always worked out, because no later instruction replaces
  them.
- The accumulators remember an overflow (`acc_over`, `vacc_over` in the context). Whoever copies `vacc` somewhere else has to copy `vacc_over` too: the `take` and `give` of `ps2/vu`, a debugger.

### What reaches the bridge

`Host::cop2`, through the words `MIPS_VU0_*` of `recomp.h`:

| `Cop2` | When |
|---|---|
| `start_program` | `vcallms`, `vcallmsr`: `value` is the byte address in the unit's program memory. The text goes on when the call comes back, so the program has run by then |
| `wait` | the forms with `.i`, before the move |
| `write_control` | `ctc2` to 28 (reset) and 31 (starts a program of unit 1), with the whole value |
| `read_control` | `cfc2` from 28 to 31, and `bc2f`, `bc2t` and their likely forms: register 29, of which they look at bit 8, "vector unit 1 is running" |
| `read_unit1`, `write_unit1` | `vlqi` and the others with an address from 0x400 on: the registers of unit 1, a lane at a time. `reg` = 32-bit lanes from the start of the window: `vf[reg / 4]` below 128, then the integer and control registers |

Everything else is read and written in the context: `vu_tpc` (26) and `vu_cmsar0` (27) too. The unit's data memory is loaded and stored at 0x11004000, where the Emotion Engine sees it.

## Where it differs from the console

- **Time.** `emit/flow_cost.cpp` counts one cycle for each of these instructions, also for the divider (the vector unit's takes 7, and 13 for `vrsqrt`), and none for a wait.
- **Pipelines.** An instruction is over before the next one begins: Q, the flags and the accumulator are new at once. That is what macro mode shows a program, but for one that reads Q without waiting for it.
- **A store can start a program of vector unit 0** through the registers of its interface, and that program could read the flags that macro mode left. Where they were left out, it sees older ones. The same goes for a
  program that reads flags across an interrupt.
- **Reserved control registers** read as what a console gave after 0xFFFFFFFF was written to them: 19 as 0x2E30, 24 as 0x0C0C, 23 and 25 as 0. What they are is not known.
- **Not known**: whether a lost product sets the bit of status that stays on the vector unit, as it does in `fcr31`; here it does.

## Tests

| Test (`nue_test_legacy_mips_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `ee_float` | coprocessor 1 through the whole path (assembler, tool, compiler): every operation, again with the result over each operand; flags, control registers, moves, branches; a product of two lists, a vector made as long as 1 | 901 lines recorded on a PlayStation 2, all of `ee_float_{arithmetic,muldiv,sqrt,convert,compare}.expected`, 18 states of `fcr31` from `ee_float_fcr.expected`, lines of `transfer.expected` and `branch.expected`. The flags of every operation, over 1500 operands each: `ee_float_reference.hpp` |
| `ee_float_vu0` | macro mode, what calculates: all 84 forms of sums, products, maxima and minima, for three fields of lanes, over each operand, to `vf0`, with their flags seen and not seen; conversions; the divider; clipping; random numbers; flags with a reader behind the operation, on one of two ways, at the top of a loop, in a called function; a transformation with a division by w | `ee_float_reference.hpp`; `tests/vu/{games/triace,upper/clip,lower/random}.expected`, quoted in the test |
| `ee_float_unit` | macro mode, the rest: integer registers, moves, all 32 control registers, the unit's memory with its end and the window on unit 1, programs, branches; what the bridge is asked | 106 lines of `ee_float_vu0_integer.expected`; `transfer.expected`, quoted |
| `ee_float_ops` | the functions of `ops/ee_float.hpp` alone, over some hundred thousand operands; quotients and roots are one of the two neighbours of the exact value, products at most one less; four lanes against one; the same bits in every rounding mode of the host | `ee_float_reference.hpp`, which is first asked for the 901 recorded lines itself; whole-number division; values measured on a console (below) |
| `ee_float_emit` | no word without a translation; the assembler of the tests, the decoder and the emitter mean the same by a name; the text for register 0, waits, control registers; for 14 things that can stand between two operations, for branches, slots, loops, calls and jump tables, whether the flags of the first are worked out | the table of the processor (rabbitizer), the contract of `emit/unit.hpp` |

`ee_float_reference.hpp` has the same rules written another way: sums as exact doubles, the adders of the multiplier and the divider one column at a time. [asm/vu0.hpp](asm/vu0.hpp) assembles all of these instructions, for
the tests of other packages too.

Not checked against a console by us: the last place of quotients and roots beyond the recorded lines, and of products beyond them and four of `triace`. It follows from the way the circuits are wired, for which there are only
the sources named below. For sums and products, a console's owner reports there that 65,536 of them agree with the same rules.

## Origin

| What | From | Licence |
|---|---|---|
| `ee_float_*.expected`, the constants in `ee_float_records.hpp`, the lines quoted in the tests | [unknownbrackets/ps2autotests](https://github.com/unknownbrackets/ps2autotests) `97469ffbed8631277b94e28d01dabd702aa97ef3`: `tests/cpu/ee_fpu/{arithmetic,muldiv,sqrt,convert,compare,fcr}.expected`, `tests/cpu/vu0_macro/integer.expected` (unchanged but for the ends of the lines); `ee_fpu/{shared.h,fcr.cpp,transfer.expected,branch.expected}`, `vu0_macro/transfer.expected`, `tests/vu/{games/triace,upper/clip,lower/random}.{cpp,expected}` (values) | ISC, (c) 2014 ps2autotests project contributors: `src/legacy/mips/licenses/unknownbrackets__ps2autotests.txt` |
| how the multiplier and the divider are wired | [TellowKrinkle/PS2Float](https://github.com/TellowKrinkle/PS2Float) `278e158046f026cca02f1faa4c3cf9b987076620`. Read for the facts, nothing copied: `lost_carry` and `detail::digits` are NUE's own | no licence |
| sums that are too small, the flags of the divider, of a lost product and of `rsqrt`, the accumulator's memory | measured on an SCPH-90000 by "pstef" and reported in the discussion of [PCSX2 pull request 12001](https://github.com/PCSX2/pcsx2/pull/12001). About twenty numbers, no text and no code | facts, from a GPL-3.0+ project's discussion |
| the operations and their translators | NUE's own. Read beside the above, nothing copied: [jpd002/Play-](https://github.com/jpd002/Play-) `fcca0c4ad8dc6cbc4f182194a067247a9c564f7c`, `Source/ee/{COP_VU,VUShared,FpAddTruncate,FpMulTruncate}.cpp` (BSD-2-Clause); PCSX2 `pcsx2/{FPU,VU0,VUops,VUflags,COP2}.cpp`, `x86/iFPUd.cpp` (GPL-3.0+, behaviour only) | |
