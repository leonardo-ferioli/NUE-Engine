# The SPU's instructions: table, operations, interpreter

| Where | What |
|---|---|
| `decode/ops.inc`, `decode/spu_isa.hpp` | the 194 instructions as data: format, opcode, operands, what each reads and writes; `decode()`, `encode()`, `target()`, `text()` |
| `include/nue_legacy/cell_spu/ops.h`, `ops/` | one function for each instruction that computes, on registers. The recompiled code, the interpreter and the tests call the same ones |
| `include/nue_legacy/cell_spu/ops/control.h` | links, interrupts, and the channels that are the processor's own (13, 14, 15) |
| `interp/` | `interpret()` of `runtime.hpp` |
| `tests/legacy/cell_spu/spu_asm.hpp` | an assembler over the table, with labels, local store images and program files: for the tests of every module that needs an SPU program |

## Implemented

All instructions that the SPUs of a PlayStation 3 have. The five comparisons of doubles that only later processors have (`dfceq dfcmeq dfcgt dfcmgt dftsv`) are illegal, as every other word
that is no instruction: `SPUHost::illegal` gets the address and the word, and `ctx.pc` stays there.

**Single precision** is not IEEE on an SPU: an exponent of 255 is a number like the others, one of 0 is the number 0, and results are cut off. `fa fs fm fma fms fnms csflt cuflt cflts cfltu`
have two forms. `fast::` uses the host's vector unit in the state of `ops/host_mode.h` (round toward zero, denormal numbers are 0), looks at the result, and does what reached the host's
largest number again with `exact::`, which computes with integers. In that state both give the same for every operand; the tests compare them bit by bit. A file that defines
`SPU_EXACT_FLOAT` before it includes `ops.h` gets the exact ones under the plain names, and needs no state of the host.

**The flags of single precision in FPSCR** (overflow, underflow, "not what IEEE says", division by zero) come from a second form of eleven functions, which takes FPSCR behind the other arguments:
`spu_fa(ra, rb, fpscr)`, in `ops/float_flags.h`. `isa::notes()` says which instructions they belong to. The interpreter always uses it. The short form gives the same result and leaves FPSCR alone,
which nobody notices in a program without `fscrrd`: the recompiler can take it there, and has to take the long one where a program reads the flags.

**Double precision** is computed with integers: rounding by FPSCR for each half, denormal operands as zeros, one NaN, and the sticky flags of FPSCR for doubles.

**Interrupts.** E and D of the branches to a register count when the branch is taken. An event that waits is taken after a taken branch and after `rdch` and `wrch`, when interrupts are allowed.
The console may take one between any two instructions.

**The interpreter** keeps each decoded word by its address, with the word, and compares it the next time. So nothing has to be dropped when `ctx.image_changed` moves, and code that is changed
without `sync` runs as it is then. It puts the host into the SPU's state when its caller has not. It ends with the steps, where the given image has a function, or when `ctx.leave` is set;
a `heq` and its like set `kHalted` when the host leaves `ctx.leave` alone.

## Accepted and ignored

- `hbr hbra hbrr` (hints), `nop lnop dsync`. `sync` counts `ctx.image_changed` and does nothing else.
- `mtspr`; `mfspr` gives 0. No program of a game has a special register to use.
- `stopd` stops with the code 0x3FFF and does not say which registers it names.

## Missing

- **`cflts` and `cfltu` with a scale above 158 and an enormous operand.** ps3recomp measured results on a console that follow no rule anybody found. No assembler writes such an instruction, as
  scales end at 127. The nearest integer is given, `spu_conversion_unknown()` tells such an operand, and the interpreter writes a line to the log.

## Where a result is not known to be the console's

- The flags of FPSCR, for singles and for doubles: no recording has them, so they are as the document (SPU Instruction Set Architecture 1.2, chapter 9) puts them. It leaves room in two places.
  A result that is larger than the largest single only by digits that are cut off counts as an overflow here; and `fi` has both its registers for operands, though it takes only the lower bits
  of one.
- E and D set together have no meaning in the document. D counts.
- The results of the arithmetic were compared with those recorded on a console, below.

## Tests

| Test | What |
|---|---|
| `nue_test_legacy_cell_spu_contract` | the public headers compile; the order of the bytes in a register, loads and stores that wrap |
| `..._decode` | every opcode against a second list; all 2048 beginnings of a word, with the rest at random: to fields and back; text; operands that do not fit |
| `..._ops` | each function against `reference.hpp`, which is written from the document without vectors and without floating point: edges with edges, every number an instruction can carry, 20,000 rows at random each; the exact forms, and those with flags; what needs no state of the host, without it; that the operands tell every instruction from every other; the precision of the estimates |
| `..._ops_exact`, `..._ops_fused` | the same with `SPU_EXACT_FLOAT`, and on x86-64 with `-mfma` |
| `..._ops_flags` | the flags of single precision: 42 rows with the results that exact fractions give for them, each in all four words; division by zero; that flags stay; that operands at random show every flag there is |
| `..._ops_recorded` | 156 digests over 220,000 results, computed outside by a model that says the same as 352,000 lines recorded on a PlayStation 3 (ps3autotests) |
| `..._ops_recorded_files` | these lines themselves, when `NUE_PS3AUTOTESTS` names a checkout; without one, only its reader is tested and the rest is skipped |
| `..._ops_console` | the rows of `cflts` and `cfltu` that ps3recomp measured |
| `..._interp` | programs: a loop on a channel, a function that calls itself, a jump table, addresses without their low bits and round the end of the local store, code that writes code; every instruction from its word; a program that reads FPSCR; each branch, halt, stop, illegal word; steps and images |
| `..._interp_interrupts` | E and D of every branch to a register, taken or not; the handler; SRR0 |

**Where they ran.** In CI (`legacy-ppc`) on Linux x64, Windows x64 and Linux ARM64, and on Linux x64 with this module built by itself: all of them passed, but for two. `..._ops_fused` exists on
x64 only, as ARM64 always computes that way. `..._ops_recorded_files` is skipped there, because the runners have no checkout of ps3autotests: its reader ran on lines of its own, never on the real
files. That comparison was made outside, by the model of `..._ops_recorded`. For Android ARM64 the module compiled, and nothing ran. Nothing is only written.
