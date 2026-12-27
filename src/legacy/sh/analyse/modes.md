# Floating point of the SH-4

The 39 rows of the table with `kFpu`: what they do when they run (`include/nue_legacy/sh/ops/fpu.hpp`, `ops/vector.hpp`, `rounding.hpp`), how the tool writes them (`emit/fpu.cpp`, `emit/vector.cpp`), and how it finds out which form of
an instruction is meant (`analyse/modes*`).

| File | What |
|---|---|
| `ops/fpu.hpp` | arithmetic on bit patterns, single and double; `fmov` of pairs; the words `SH_LOAD_PAIR`, `SH_SINGLE` ... of generated code |
| `ops/vector.hpp`, `runtime/vector.cpp` | `fipr`, `ftrv`, `fsca`, `fsrra` over [an integer model of the chip](../third_party/sh4fpu/README.md) |
| `rounding.hpp` | the host's rounding mode and what it does with small numbers follow FPSCR |
| `emit/fpu.cpp`, `emit/vector.cpp` | the text of each instruction |
| `analyse/modes.cpp` | all functions: first what each does to FPSCR, then in which mode each is entered |
| `analyse/modes_follow`, `modes_step` | one function |
| `analyse/modes_state` | what is known of a register |

## Coverage

| | |
|---|---|
| Implemented | all 39 rows: `fmov` in its seven forms, one register or a pair (`DRn`, `XDn`), `fldi0`, `fldi1`, `flds`, `fsts`, `fabs`, `fneg`, `fadd`, `fsub`, `fmul`, `fdiv`, `fsqrt`, `fmac`, `fcmp/eq`, `fcmp/gt`, `float`, `ftrc`, `fcnvds`, `fcnvsd`, `fipr`, `ftrv`, `fsca`, `fsrra`, `frchg`, `fschg`, and the eight that move FPSCR and FPUL. RM (nearest, towards zero), DN, PR, SZ and FR of FPSCR |
| Accepted, without effect | the enable bits of FPSCR and SR.FD: no instruction of the FPU causes an exception |
| Missing | the cause and flag bits are not computed: FPSCR keeps what the program wrote there. No program is known that looks |

## Where it differs from the chip

- **DN clear and an operand that is not a normal number.** The chip refuses it with an exception; here it is computed. Programs run with DN set.
- **A result that only rounding brings up to the smallest normal number**, with DN set: x64 keeps it, ARM64 makes it zero. What the chip does was not found out.
- **`fmac`, `fldi0`, `fldi1` with PR set, `fcnvds`, `fcnvsd` with PR clear, `fschg` and `frchg` with PR set, `fmov` with PR and SZ set**: the manual leaves them open. They do the same as in the other mode.
- **RM 2 and 3** do not exist on the chip and round to the nearest.
- **An odd register number in a double operation** counts as the even one below it.

## Decisions

- **The host's arithmetic, in the guest's mode.** A single operation of the chip is an IEEE operation, and so is the host's, so there is nothing to compute by hand but the exceptions below. The code has to be compiled with
  `-frounding-math -ffp-contract=off` (`nue_sh_generated_options`), or the compiler rounds ahead of time and to the nearest.
- **One NaN.** Every result that is no number is `7FBFFFFF` (`7FF7FFFFFFFFFFFF`), the chip's, not the host's, and x64 and ARM64 do not agree about theirs. It costs a comparison for each operation; `SH_HOST_NAN`, for the whole program,
  leaves it out.
- **`fmac` rounds once.** ARM64 has the instruction, x64 when it is compiled for it. Otherwise the sum is made in a double and, to the nearest, made odd when it is not exact, so that rounding it again cannot go wrong.
- **The four of the chip's own are exact**, on every host the same. `SH_FTRV_FAST` makes `ftrv` and `fipr` a sum in doubles that is rounded once: a few units in the last place away, and much faster. It is for a port to choose.
- **A pair in memory** has its first register at the lower address, whatever the byte order. That is not a `double` of a little-endian machine, and compilers know. A device gets the eight bytes at once (`Host::read`, `Host::write`).
- **`fabs` and `fneg`** change bit 31 of FRn: the sign in both precisions.

## Which mode

`1111nnnnmmmm0000` is `fadd FRm,FRn` or `fadd DRm,DRn` by FPSCR.PR, and `fmov` moves four bytes or eight by SZ. The code can always ask FPSCR, and does where nothing is known. Where the tool knows the bit it writes the one form.

A function is followed in terms of what it is entered with: "SZ is what it was, the other way round", "FPSCR is what r4 was". Numbers in registers are followed as far as programs make FPSCR from them (literals, `mov`, `shll16`, `or`, `and`,
`xor`, `sts` and `lds`), and words that the function keeps on its own stack, also behind a push of a floating point register, which goes 4 bytes or 8 by SZ. The result is a summary, what the function does to FPSCR and the registers until it
returns; callers put their own knowledge in it, and all functions are gone over until no summary changes. A callee may leave SZ changed, and callers rely on it. Then the modes go the other way: a function is entered in the mode that all of
its callers have at the call.

- **Calls that nobody can follow** (a pointer) can mean every function whose address is somewhere in the program's data or goes somewhere where it is not followed (memory, an argument, one of two values). What such a call does is what all of
  those have in common, and those functions are entered in the mode of all such calls.
- **Entered from outside**, in any mode: the entry point, handlers of the processor, and functions that nobody in the program is seen to call and whose address is nowhere.
- **Behind a function that does not go back to its caller** (a task switch, `longjmp`), behind `trapa` and at labels that nothing in the function leads to, nothing is known.

What cannot be proved is not claimed. What is taken for granted:

1. A call leaves r8 to r15 and the caller's part of the stack as they were, unless the callee is seen to change them. The convention of both compilers.
2. Nobody writes over what a function has pushed through a pointer that is not seen to point there.
3. An interrupt leaves FPSCR as it was. A program whose interrupts do not cannot work on the console either.
4. A port that calls a function of the guest that the guest also calls does it in the guest's mode, and a function that a port replaces does to FPSCR what the original does.

**`SH_CHECK_MODES`**: compiled with it, generated code looks at FPSCR in front of every instruction that was written for one mode, not only at the entry of a function, and stops with the address when it is wrong. For the first runs of a new
port, and whenever geometry flies apart.

## Tests

`tests/legacy/sh`. The guest programs are compiled with `SH_CHECK_MODES`.

| Test | Checks | Where the expected results come from |
|---|---|---|
| `vector` | `fsca` for all angles and both roundings, its 16 points by hand, half a turn exactly + 0; `ftrv` against exact sums, matrices that only move numbers; which operand of `fipr` is which; infinities, NaN, overflow; `fsrra` of special numbers, of powers of four, of 50,000 others; that the host's mode does not matter and PR stops all four | sums in 64-bit whole numbers, with the error that the adder makes by its construction; definitions; a checksum and four inner products from a Python version of the same model. Nothing was compared with a console |
| `fpu_cases` | every row, with every choice of registers that matters, alone, in a delay slot, and where the tool knows the mode, in every mode: 27 rows that move bits from states made by chance, and 12 that compute on 2,300 operands. The way to one rounding without an instruction for it | `fpu_model.hpp`, a second model of the moves; `fpu_vectors.inc`, exact fractions rounded once (`fpu_vectors.py`) |
| `fpu` | programs: a third in both roundings, a program that changes the rounding, a function entered in each mode, a callee that leaves SZ changed, registers kept on the stack in both sizes, both banks, store queues, a matrix loaded with `frchg` and with pairs, comparisons with NaN; the same with `SH_FTRV_FAST` | by hand |
| `modes` | the modes in small functions, by address: constants, bits made in registers, loops, branches, calls that change SZ or not, pushes in both sizes, pointers, task switches, `trapa`, tables, tail calls | by hand |
| `modes_walks` | 300 programs made by chance, run by a small processor in the test: where the analysis says something, it has to be so, and it has to say something often enough | the run |
| `modes_emit` | the text of all 39 rows for everything that can be known of the mode | by hand |

## Origin

`third_party/sh4fpu` from MAME (MIT). Everything else is NUE's own. That a callee's effect on SZ has to be followed, and that summaries over the call graph do it, is what [phobos665/dream-recomp](https://github.com/phobos665/dream-recomp)
`51ca276` found out on real programs (GPL-2.0: its documents were read, nothing was taken). The rounding to odd is S. Boldo and G. Melquiond, "Emulation of a FMA and correctly rounded sums: proved algorithms using rounding to odd" (2008);
the error of a sum is Knuth's.
