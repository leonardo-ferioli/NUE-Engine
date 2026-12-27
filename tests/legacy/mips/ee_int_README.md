# The Emotion Engine's own whole-number instructions

Part of [the recompiler of the MIPS consoles](../../../src/legacy/mips/README.md): the groups `emit_r5900` (`src/legacy/mips/emit/r5900.cpp`) and `emit_mmi` (`src/legacy/mips/emit/mmi*.cpp`, one file for each sub-group of
the processor's table), and what their text calls at run time: [ops/r5900.hpp](../../../include/nue_legacy/mips/ops/r5900.hpp) and [ops/mmi.hpp](../../../include/nue_legacy/mips/ops/mmi.hpp).

## What it covers

Everything the R5900 adds to MIPS III for whole numbers. Nothing of the group is accepted and ignored, and nothing is missing: `nue_test_legacy_mips_ee_int_emit` asks for every function and every sub-function of opcode
0x1C with registers and with `$0`, and each word that the decoder takes for an instruction has a translation.

| | Instructions |
|---|---|
| 128-bit memory | `lq`, `sq`: the low four bits of the address are ignored |
| multiplier with three operands | `mult`, `multu`, `madd`, `maddu`: the low word also goes to `rd` |
| second multiplier and divider, HI1 and LO1 | `mult1 multu1 madd1 maddu1 div1 divu1 mfhi1 mflo1 mthi1 mtlo1` |
| shift amount register | `mfsa mtsa mtsab mtsah`, `qfsrv` |
| add, subtract | `paddb/h/w psubb/h/w`, signed saturation `padds* psubs*`, unsigned `paddu* psubu*`, `padsbh` |
| compare | `pcgtb/h/w pceqb/h/w pmaxh/w pminh/w pabsh/w` |
| logic, shifts | `pand por pxor pnor`, `psllh psrlh psrah psllw psrlw psraw`, `psllvw psrlvw psravw`, `plzcw` |
| lanes to other places | `pextl* pextu* ppac* pcpyld pcpyud pcpyh pinth pinteh pexeh pexew pexch pexcw prevh prot3w`, `pext5 ppac5` |
| multiply, divide in parallel | `pmultw pmultuw pmaddw pmadduw pmsubw`, `pmulth pmaddh pmsubh phmadh phmsbh`, `pdivw pdivuw pdivbw` |
| HI and LO, 128 bits | `pmfhi pmflo pmthi pmtlo pmthl.lw`, `pmfhl.lw .uw .slw .lh .sh` |

What is easy to get wrong, and how it is here:

- The upper 64 bits of a register stay as they were in everything that is not a parallel operation or `lq`. `plzcw` and `mfsa` are not: they write 64 bits.
- 32-bit results are sign extended to 64 bits, in `rd`, in HI and in LO, the unsigned ones too (`multu`, `divu1`, `psrlvw`).
- `rd` may be an operand: functions return their result and never write in place. `$0` as `rd` drops the result, and HI and LO are written all the same.
- `phmadh` and `phmsbh` leave something in the odd words of LO and HI that the manual does not describe: the product of the odd halfwords, and for `phmsbh` its complement. That is what the console does.
- A zero divisor and 0x80000000 / -1 have the results of `div` and `divu` in every lane.
- `por` with `$0`, and `paddub` with `$0`, are written as a copy.

The functions are loops over arrays, without intrinsics: the compiler makes vectors of them on x64 and ARM64. No code of anybody else is in the output.

## Where it differs from the console

- **Time.** `emit/flow_cost.cpp` counts the scalar multiplications and divisions of both pairs, and one cycle for each parallel instruction, also for `pmultw` or `pdivw`, for which the processor needs more. Two
  instructions that the processor issues together count as two.
- **Pipelines.** Each instruction is over before the next one. Delays and restrictions between neighbours (`mtsa` just before `qfsrv`, HI and LO read right behind a multiplication) do not exist here.
- An operand of a 32-bit instruction that is not the sign extension of its low word: the manual leaves the result open. The low word counts, as on the console wherever the records ask.

## Tests

| Test (`nue_test_legacy_mips_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `ee_int` | every operation through the whole path (assembler, tool, compiler): result, HI, LO, HI1, LO1; again with the result over each operand and in `$0`, which must agree; `$0` as an operand; every amount of the six shifts; `sa`; `qfsrv`; `lq` and `sq` at an address that is no multiple of 16, to and from `$0`; a loop that copies and one that multiplies and adds | 2885 lines recorded on a PlayStation 2: all of `ee_int_*.expected`. `funnel.expected` and `lsu.expected` are quoted in the test. The shifts: multiplication and division |
| `ee_int_ops` | the functions of `ops/mmi.hpp` and `ops/r5900.hpp` alone, over 3000 random sets of operands each, with many lanes at the ends of their range; the shuffles over registers whose bytes all differ | the definitions, a lane at a time in 64-bit arithmetic. A model of them in Python agreed with all the recorded lines before it gave the constants of the shuffles |
| `ee_int_emit` | no word of the group without a translation; the assembler of the tests, the decoder and the emitter mean the same by a name; which registers each reads and writes; the text for `$0`, copies, devices | the table of the processor (rabbitizer), the contract of `emit/unit.hpp` |

`ee_int_operations.hpp` is the list of instructions that the maker of the guest and the tests share. [asm/r5900.hpp](asm/r5900.hpp) assembles all of them, for the tests of other packages too.

Not checked against the console: `mtsab` and `mtsah` with a register and a negative number, which follow the rule that the other lines show.

## Origin

| What | From | Licence |
|---|---|---|
| `ee_int_*.expected`, the constants in `ee_int_records.hpp`, the lines quoted in `test_ee_int.cpp` | [unknownbrackets/ps2autotests](https://github.com/unknownbrackets/ps2autotests) `97469ffbed8631277b94e28d01dabd702aa97ef3`, `tests/cpu/ee_simd/{arithmetic,compare,logic,shuffle,muldiv}.expected`, `tests/cpu/ee/muldiv.expected` (unchanged but for the ends of the lines); `ee_simd/{shared.h,muldiv.cpp,funnel.cpp,funnel.expected}`, `ee/{lsu.cpp,lsu.expected}` (values) | ISC, (c) 2014 ps2autotests project contributors: `src/legacy/mips/licenses/unknownbrackets__ps2autotests.txt` |
| the operations and their translators | NUE's own, written from the records above. Read beside them, nothing copied: [jpd002/Play-](https://github.com/jpd002/Play-) `fcca0c4ad8dc6cbc4f182194a067247a9c564f7c`, `Source/ee/MA_EE.cpp` (BSD-2-Clause) | |
