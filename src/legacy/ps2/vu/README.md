# PlayStation 2: the vector units

Vector unit 0 and vector unit 1 in micro mode: programs that a game uploads and starts, taken apart once and interpreted, with everything that a program can see of the pipelines. Macro mode, where the Emotion Engine
drives unit 0 one instruction at a time, is generated code ([ops/vu0.hpp](../../../../include/nue_legacy/mips/ops/vu0.hpp)); both calculate with [ops/ee_float.hpp](../../../../include/nue_legacy/mips/ops/ee_float.hpp).

Module `nue_legacy_ps2_vu`, option `NUE_WITH_LEGACY_PS2_VU`, depends on `mips` alone. Tests `nue_test_legacy_ps2_vu_*`. What the console's modules agree on is in `include/nue_legacy/ps2/ps2.hpp`; the family is
described in [src/legacy/mips/README.md](../../mips/README.md).

## Using it

| Header (`include/nue_legacy/ps2/vu/`) | What it has |
|---|---|
| `vu.hpp` | `VectorUnit`: registers, memories, `run`, what the VIF, the GIF and the bridge connect |
| `decode.hpp` | `Instruction`, the record of a pair, `decode`, and its text |
| `operations.hpp` | one function for each instruction, without its time |
| `timing.hpp` | `Timing`: when a register, a flag, Q and P are there, and who waits |
| `reach.hpp` | which bytes belong to a program |

```cpp
VectorUnit vu1(1, code, data), vu0(0, code0, data0);      // the memories, in the EE's arena
vu0.unit1 = &vu1;                                          // the window of unit 0
vu1.kick = [&](uint32_t quadword) { gif.path1(quadword); };
vu1.code_changed(address, bytes);                          // after MPG
vu1.top = ...; vu1.itop = ...;
cycles = vu1.run(start);                                   // MSCAL; MSCNT: vu1.run(vu1.next())
```

`vcallms`: `vu0.take(ctx)`, `vu0.run(start)`, `vu0.give(ctx)`. A program runs to its end inside `run`, and the cycles that it took come back: whoever keeps the time decides what happens meanwhile.

The three lower headers are also what `ps2/vu_recomp` makes C++ of programs with. A port gives the translations to `add_natives`; `run` takes one when start, range and hash of the code memory fit, and interprets otherwise.
`met` hears once of each program that has none.

## What is there

| Folder | What |
|---|---|
| `decode/` | words to records, records to text |
| `execute/` | the upper half, the lower half, the elementary functions, the window and the length of packets |
| `program/` | the loop with branches and the end, what is kept of the code memory, reach |

| | State |
|---|---|
| Upper half | all: `add sub mul madd msub`, to a register or the accumulator, with a register, one lane, Q or I; `max mini`; `opmula opmsub`; `abs`; `ftoi itof` 0, 4, 12, 15; `clip`; `nop`. 95 codes |
| Lower half | all: loads and stores, integer registers, the three kinds of flags, branches and jumps, moves, random numbers, the divider, `mfp waitp`, the 13 elementary functions, `xtop xitop xgkick`. 69 codes |
| Bits I, E, D, T | yes. D and T stop a program when `stops` asks for it (the EE does with FBRST), and are nothing otherwise |
| Bit M | accepted and ignored: the EE waits for the whole program of unit 0, so there is nothing to release early |
| A word that is no instruction, an instruction of unit 1 on unit 0 | passed over, with a line in the log for each place. The other half of the pair is executed |
| `xgkick` without a `kick` | passed over, with one line in the log |
| A program that does not end | `mips::fatal` after `limit` cycles, with the unit, the start, the place and the instruction there |

### The pipelines

Everything is counted in cycles, so a wait moves what comes after it.

| | Modelled |
|---|---|
| Registers `vf` | there after 4 cycles; who reads one before waits, for each lane by itself. `vf0`, ACC, I and R are not waited for |
| Integer registers | loaded ones (`ilw`, `ilwr`) as `vf`; calculated ones are there for the next pair |
| A conditional branch directly after its register was calculated | sees the old value; when the instructions before wrote it too, one in each cycle, the value from before the first of them, up to four back. After any wait, the new one. `jr` and `jalr` see the new one |
| MAC, status, clip flags | seen after 4 cycles, nobody waits; also what `fsset` and `fcset` set |
| Q | seen after 7 cycles (`div`, `sqrt`), 13 (`rsqrt`), and the divider's bits of status with it. `waitq` and another division wait |
| P | seen after 11 (`esadd`), 12 (`ercpr esqrt esum`), 18 (`eleng ersadd ersqrt`), 24 (`erleng`), 29 (`esin`), 44 (`eexp`), 54 cycles (`eatan eatanxy eatanxz`). `waitp` and another function wait one cycle less |
| Both halves of a pair | read before either writes. Of two results for one `vf` register the upper one stays, whatever the lanes; the lower half's integer register still counts. `clip` stays over `fcset`; of a sum beside `fsset`, only the flags that do not stay are left |
| Branches | one slot. A branch in the slot of a branch: one pair at the first target, then the second. A link says where the pair after the slot is, also there |
| E | one more pair, wherever that is; in the slot of a branch, the one at its target. The end is when the last result has arrived |
| `xgkick` | one packet at a time, two cycles for a quadword; the pair after a second one waits for the first packet. What the pair directly after `xgkick` stores is part of the packet |

## Where it differs from the console

- **A packet is sent whole** when its transfer begins. On the console it is read while the program goes on, and a program that is slower than the transfer, or that writes over a packet on its way, sees that. The time is
  counted, the data is not read late.
- **The Emotion Engine stands still** while a program runs, unless the caller gives it the cycles afterwards. A program that waits for the EE to change its memory never ends here.
- **Between two programs nothing is on its way**: a packet that the last one sent does not hold up the first `xgkick` of the next.
- **The graphics chip is always ready**: a packet never waits for path 2 or 3.
- **E in the slot of an E**: the program ends after the first one's slot. What the console does is not known.
- **The last place of the elementary functions** is what a console gave for 208 operands; for others it follows from the same order of operations, which was found by trying (`execute/elementary.cpp`).
- **Not measured, and taken from how other implementations behave**: `fsset` and `fcset` beside a sum or a `clip`, and what of the end of a program counts as time (PCSX2); what a branch sees of a register that was written
  several times in a row (PCSX2 and Play!, whose rules agree up to four times).

What a jump through a register can reach is not always in the code: `reach` takes `jr` for a return to the program's own calls, and gives the whole memory when there are none.

## Tests

| Test (`nue_test_legacy_ps2_vu_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `records` | the programs of ps2autotests, with their output line by line: 208 elementary functions, 27 programs around Q, 151 integer instructions, random numbers, clipping, `jalr`, data of a game | `records_*.expected`: 834 lines recorded on a PlayStation 2 |
| `programs` | 21 programs that depend on the pipelines: flags of sums before and after a wait, loops whose rounds take different times, branches after their register, Q and P together, a branch in a slot | Play!'s `tools/VuTest`, each of which came from a game |
| `decode` | the text of all 164 instructions and the codes that are none; lanes, registers and latencies of what is waited for; the range of a program | the assembler of the tests, whose numbers are those of Play! and ps2autotests; ps2tek |
| `operations` | 84 forms of sums, products, maxima and minima, over their operands, with MAC and status, 38,000 programs; conversions, quotients, roots; loads and stores with the ends of the memory; moves; flags; every branch over every sign | [ee_float_reference.hpp](../../../../tests/legacy/mips/ee_float_reference.hpp), the numbers written another way, itself checked with a console's answers; otherwise the definition, written out in the test |
| `timing` | each latency cycle by cycle, for each kind of reader and each pair of lanes; the cycles of programs; status and clip flags that are set; both halves on one register; branches after one to six writes; the end; packets | ps2tek's table, and the rules above |
| `unit` | translations, `met`, code that changes, what a program leaves, `take` and `give`, the window, D and T, what is passed over, a program without an end | `vu.hpp` |
| `transform` | a program as games have them: vertices through a matrix, clipped, divided, in a packet for each of two buffers, with its cycles | the host's floating point, with numbers that nothing is cut off from; cycles counted by hand |

[assembler.hpp](../../../../tests/legacy/ps2/vu/assembler.hpp) assembles every instruction, and [unit_support.hpp](../../../../tests/legacy/ps2/vu/unit_support.hpp) is a unit with memories, for other tests too.

Not checked against a console by us: cycles, but for what `records` shows of them; the time of packets.

## Origin

| What | From | Licence |
|---|---|---|
| `tests/legacy/ps2/vu/{assembler.hpp,test_programs.cpp}` | [jpd002/Play-](https://github.com/jpd002/Play-) `fcca0c4ad8dc6cbc4f182194a067247a9c564f7c`, `tools/VuTest/*`: the assembler and all 21 tests, ported | BSD-2-Clause, (c) 2006-2026 Jean-Philip Desjardins: [licenses/jpd002__Play-.txt](licenses/jpd002__Play-.txt) |
| the constants of the series in `execute/elementary.cpp` | the same, `Source/ee/MA_VU_Lower.cpp`. The rest of `Source/ee/{MA_VU_Upper,MA_VU_Lower,VUShared,VuAnalysis,VuBasicBlock}.cpp` was read, not ported: it makes machine code | the same |
| `tests/legacy/ps2/vu/{records_*.expected,test_records.cpp}`, the numbers of the instructions in `assembler.hpp` that Play!'s does not have | [unknownbrackets/ps2autotests](https://github.com/unknownbrackets/ps2autotests) `97469ffbed8631277b94e28d01dabd702aa97ef3`, `tests/vu/{lower,upper,games}/*.{cpp,expected}`, `test_runner.cpp`, `assemble/ops.cpp`: the records unchanged but for the ends of the lines, the programs ported | ISC, (c) 2014 ps2autotests project contributors: [licenses/unknownbrackets__ps2autotests.txt](licenses/unknownbrackets__ps2autotests.txt) |
| the decoder, the loop, the pipelines, the operations | NUE's own. Facts from [PSI-Rockin/ps2tek](https://github.com/PSI-Rockin/ps2tek) `1c9166066c3ab9ad089a4d12088acaa9476df4b6` (no licence: nothing copied). [PCSX2](https://github.com/PCSX2/pcsx2) `a8609264`, `pcsx2/{VUops,VU0microInterp,VU1microInterp}.cpp`, `x86/microVU_Analyze.inl` (GPL-3.0+), was read for behaviour; nothing copied | |
