# Coprocessor 1 of the Nintendo 64 and the PSP

Part of [the recompiler of the MIPS consoles](../../../src/legacy/mips/README.md): the groups `emit_fpu_vr4300`, `emit_fpu_allegrex` and the branches `condition_fpu` (`src/legacy/mips/emit/fpu_*.cpp`), what they call
at run time ([ops/fpu.hpp](../../../include/nue_legacy/mips/ops/fpu.hpp)), and the border of the rounding mode ([rounding.hpp](../../../include/nue_legacy/mips/rounding.hpp)). The PlayStation 2's floating point is another one
and has its own files.

## What it covers

| | `vr4300` | `allegrex` |
|---|---|---|
| `add sub mul div sqrt abs neg mov` | `.s`, `.d` | `.s` |
| `round trunc ceil floor` and `cvt` to whole numbers | `.w`, `.l`, of singles and doubles | `.w` |
| `cvt.s`, `cvt.d` | from the other format, from words and longs | `cvt.s.w` |
| the sixteen `c.<condition>`, `bc1f bc1t bc1fl bc1tl` | yes | yes |
| `mfc1 mtc1 cfc1 ctc1 lwc1 swc1` | yes | yes |
| `dmfc1 dmtc1 ldc1 sdc1` | yes | - |
| rounding: the four modes of fcr31 | arithmetic, `cvt`; `round trunc ceil floor` have their own | the same |
| FS (small results) | yes, with the smallest normal number when the mode rounds away from zero | yes, zero in every mode; a small number plus zero stays |
| FR (32 registers or 16 pairs) | read while the program runs, for odd numbers only | - |

Control registers: `cfc1` of register 0 gives the revision (0xA00, 0x3351), of 31 the register with the bits that exist, of the others 0. `ctc1` to anything but 31 does nothing.

Not translated, and reported by the tool with their address: the formats that the VR4300 itself refuses (`cvt.s.s`, `cvt.d.d`, `cvt.w.w`, `cvt.l.w` and their kind, `dcfc1`, `dctc1`: the chip raises "unimplemented operation"), and `dmfc1` and `dmtc1` in a program of the PSP, which the decoder
lets pass and the processor does not have.

## Where it differs from the consoles

- **No floating point exception is raised.** The enable bits are kept and read back, nothing more. A program of the Nintendo 64 that divides zero by zero with the invalid operation enabled, as its system library sets it,
  stops on the console and goes on here with a NaN. `Host` has no word for this exception; a game that catches it would need one.
- **"Unimplemented operation"** of the VR4300 (small operands, quiet NaNs of its own kind, small results without FS, conversions out of range, longs beyond 55 bits, conversions to longs beyond 53) does not exist here: the
  operation gives its IEEE result, and a conversion the nearest end of the range. Nothing that runs on the console can notice, because there the program stops.
- **Flags and causes** are written for invalid operation, division by zero, overflow and underflow, when the result shows them. "Inexact" alone is never recorded, an overflow that the rounding mode turns into the largest number
  is not, a small result without FS is not, and the cause bits are those of the last operation that had any instead of the last operation.
- **PSP, a branch directly behind the comparison** sees the condition from before it, as the console does; also behind a comparison in the delay slot of a branch that is not taken, which nobody recorded.
  What the VR4300 does with such a pair is not known (its manual forbids it); it gets the new condition.
- FS on the PSP: whether a result is small is decided after rounding without a limit to the exponent. The recorded cases do not tell this from deciding before rounding. Operands are never cleared, conversions included: PPSSPP
  clears those of conversions, the records of the console say otherwise.
- `neg.s` and `abs.s` of a NaN on the PSP change its sign bit; that was not found recorded.

Speed: an operation is the host's and one comparison of its result; zero, NaN, infinity and small numbers take a second look. The rounding mode costs one test at each call of the host, and `ctc1` writes the host's control
register. FS stays out of it: most games of the Nintendo 64 set it once and round to the nearest, and then the border costs nothing.

## Tests

| Test (`nue_test_legacy_mips_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `rounding` | the border: guest code, a host function, a system call, back; every change from one mode to another; FS leaves the host alone | IEEE 754, neighbours of 1 |
| `fpu_emit` | the tool's text: every word that the decoder takes for an instruction of coprocessor 1 has a translation; an even register never asks for FR; a comparison and its branch agree | the decoder; the rules above |
| `fpu_ops` | the functions of `ops/fpu.hpp` by themselves: every pair of 54 singles and of 58 doubles at the edges, 200000 random pairs for each format and processor, four modes, with FS and without; conversions; the sixteen comparisons; masks | `fpu_reference.hpp`: the same operations worked out with whole numbers, without the host's floating point, and the rules of each console |
| `fpu_vr4300` | every instruction through the whole path (assembler, tool, compiler); 78 rows and 54 check values from the console; what an odd register is with FR 0 and 1 for moves, loads, stores, operations, conversions, comparisons; branches; the four modes in one function with operands that the compiler knows; `to_unsigned` as IDO writes it | the same reference; n64-systemtest; PeterLemon/N64 `CPUTest/CP1`; the FR rules: `full_vs_half_mode.rs` |
| `fpu_allegrex` | every instruction through the whole path; the rules above one by one; the branch behind a comparison, jumped to and not; the modes in one function | the same reference; the rules were read in the records of pspautotests (below), the operands and results are the test's own |

`fpu_instructions.hpp` is the list of instructions that the makers of the guests and the tests share.

## Origin

| What | From | Licence |
|---|---|---|
| which half of which register an operand is, the NaN, FS by rounding mode, the masks and the revision of the VR4300 (`ops/fpu.hpp`, `emit/fpu_vr4300.cpp`) | [ares-emulator/ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064`, `ares/n64/cpu/interpreter-fpu.cpp`. Written again from it, not copied | ISC, (c) 2004-2025 ares team, Near et al: `src/legacy/mips/licenses/ares-emulator__ares.txt` |
| rows of `test_fpu_vr4300.cpp`, the register sets of `make_fpu_vr4300.cpp` | [lemmy-64/n64-systemtest](https://github.com/lemmy-64/n64-systemtest) `196f5421173220eb2f63a7a99c64795dc0ea0698`, `src/tests/cop1/{mod,full_vs_half_mode}.rs`: values, written again in C++ | MIT, (c) 2021 lemmy-64: `src/legacy/mips/licenses/lemmy-64__n64-systemtest.txt` |
| check values in `test_fpu_vr4300.cpp` | [PeterLemon/N64](https://github.com/PeterLemon/N64) `7085543e4a19d8c539fc9e0a4d2869e788b4ed4b`, `CPUTest/CP1/{ROUND,CVT,SQRT,DIV,COP1FullMode}` | Unlicense: `src/legacy/mips/licenses/PeterLemon__N64.txt` |
| the behaviour of the PSP (NaN, FS, conversions, masks, the early branch) | read, nothing copied: [hrydgard/pspautotests](https://github.com/hrydgard/pspautotests) `59f23c0475926067c3605a05d9e58ec7d13904f8`, `tests/cpu/fpu` (its licence file is a placeholder: no licence); [hrydgard/ppsspp](https://github.com/hrydgard/ppsspp) `29f0a23d470b160606fe0c25f0f663baa3b8d226`, `Core/MIPS/{Interpreter,MIPS}.cpp` (GPL-2.0-or-later) | |
| the numbers of the rounding modes in MXCSR and FPCR | NUE's own `src/legacy/x360/include/nue_legacy/x360/ppc_context.h` | |
