# Scalar floating point of 64-bit code

`float.cpp` turns each instruction into one call of `nue_legacy/arm/a64/float.h`. Behind those names stand the header set of `third_party/totk-pc-recomp` and, for who wants the flags of FPSR,
`nue_legacy/arm/a64/float_exact.h`, a model of the processor's floating point in whole numbers that is NUE's own.

## What is implemented

| Group | Instructions |
|---|---|
| Moves | `fmov` between registers of a kind, between the two kinds (`s` and `w`, `d` and `x`, the upper half of a vector register and `x`), of its 256 numbers |
| Arithmetic | `fadd fsub fmul fdiv fnmul fsqrt fabs fneg`; `fmadd fmsub fnmadd fnmsub`, rounded once; `fmax fmin fmaxnm fminnm` |
| To whole numbers | `frintn frintp frintm frintz frinta frintx frinti` |
| Conversions | `fcvt` between half, single and double, all six; `fcvtn fcvtp fcvtm fcvtz fcvta` to integers of 32 and 64 bits with and without a sign, `fcvtz` with a point; `scvtf ucvtf` from both, with a point |
| Comparisons | `fcmp fcmpe` with a register and with 0, `fccmp fccmpe`, `fcsel` |

Singles and doubles, all of it. The scalar forms of Advanced SIMD (`scvtf s0, s1`, `fabd`, `fmulx`, `faddp`, `fcmeq` and their like) are rows of another part of the table and belong to `simd.cpp`.

```
c.v[0] = a64_v(a64_fmadd_s(c, a64_s(c.v[1]), a64_s(c.v[2]), a64_s(c.v[3])));      fmadd s0, s1, s2, s3: a64_v is a register with that number in it and nothing else
c.x[0] = a64_fcvts_s<32>(c, a64_s(c.v[1]), kA64TowardsZero, 16);                  fcvtzs w0, s1, #16
if (c.z) a64_fcmp_d(c, a64_d(c.v[1]), a64_d(c.v[2])); else a64_set_flags(c, 5);   fccmp d1, d2, #5, eq
c.v[0] = a64_v(c.n != c.o ? a64_s(c.v[1]) : a64_s(c.v[2]));                       fcsel s0, s1, s2, lt
```

## How a result comes about

The host calculates, rounds to nearest, and flushes small numbers when the guest does. Then one comparison of the result with a limit in the context (`fp_th_s`, `fp_th_d`) says whether the console could
have another one. It passes for nearly every number. It does not for a NaN, and not for the smallest normal number, the only place where the two sides disagree about what is small; when the
guest rounds in another direction the limit is itself a NaN and nothing passes. What does not pass goes to a function outside the usual path that works out the console's answer.

`a64_set_fpcr` sees to the limits and to the host, so FPCR may change at any time, no option is needed, and the usual path never reads it. A title that never writes FPCR has 0 in it.

## FPCR

Every mode is exact: the value of each result is the processor's, bit for bit.

| Field | What it does here | Cost |
|---|---|---|
| RMode (23:22) | nearest; up, down and towards zero for arithmetic, `fcvt`, `scvtf ucvtf`, `frintx frinti` | nothing for nearest; in another direction every operation takes the function outside, which changes the host's direction and changes it back |
| FZ (24) | small operands count as 0 with their sign, and so do small results, decided before rounding as ARM does and x64 does not. Not for halves, nor for what only moves bits (`fmov fabs fneg fcsel`) | nothing: the host does the same (MXCSR FTZ and DAZ, FPCR.FZ on ARM), and a result that is the smallest normal number is looked at again |
| DN (25) | each NaN that an operation gives is `7FC00000` or `7FF8000000000000` | only where there is a NaN |
| AHP (26) | halves without infinities and NaN, up to 131008 | nothing |
| the others | not kept: the A57 has no traps (12:8, 15) and no FZ16 (19) | |

NaN: the first operand that signals, made quiet, or else the first that is one; the addend counts as the first of three; one that an invalid operation makes is positive. (x64 takes its
first operand, signalling or not, and makes a negative one.) Infinity times 0 with a quiet NaN for an addend is an invalid operation. `fmaxnm` and `fminnm` give way to a number when the other one is a quiet NaN.

Measured on the machines of the CI, by the time of `cost_*` below; one operation of doubles, each waiting for the one before it:

| | x64 | ARM |
|---|---|---|
| `fadd`, `fdiv`, `fsub`, `fmul` in turn, to nearest, FZ off or on | 1.4 ns | 1.8 ns |
| the same in another direction | 28 ns | 25 ns |
| the same with `A64_FLOAT_STATUS`, in any mode | 40 ns | 36 ns |
| `fmadd`, to nearest | 12 ns, a call | 3 ns |

`fmadd` of doubles on x64 is a call of `fma` when the program is compiled without `-mfma`, because x64 processors have the instruction since about 2013 only; the results are the same. With `-mfma` for all
recompiled code it is one instruction (not tried here). A single is calculated in double and rounded once.

## FPSR

**The cumulative flags are not kept by default.** `msr fpsr` keeps what is written (`F800009F`), `mrs` gives it back, and no operation adds to it: a program that clears the flags, calculates and looks
at them finds nothing. What a title reads there comes from `fetestexcept` of its C library; whoever ports one that does turns the next paragraph on.

`A64_FLOAT_STATUS=1`, for all recompiled code of a program, keeps them: invalid operation, division by zero, overflow, underflow, inexact, small operand flushed. Every function then calculates in whole numbers
(`float_exact.h`) and the results are the same. QC is of the saturating instructions, not of these.

## Refused, by name

- Halves in arithmetic (`fadd h0, h1, h2` and all others with that size): "arithmetic with halves came with ARMv8.2, and this processor has none". The A57 has the conversions alone.
- Sizes that no number has, `fmov` between registers of different sizes, a 32-bit integer with more than 32 bits behind the point: unallocated.

The tool fails and names the place; with `allow_problems` the guest stops there.

## Missing

- `fjcvtzs`, `frint32z` and the others after ARMv8.1: words that the processor of the Switch does not have either.
- A word of data behind a call that never comes back is a note and no error, except when it happens to look like one of the refused forms: `decode/reserved.cpp`, which decides that, does not know them.

## For who writes next to this

- **The compiler must not calculate.** It takes `x * 1.0` for `x`, works out `1.0 / 3.0` once for two different modes, compares a number that came as an integer with 0 by its bits, and makes a minimum of a
  comparison and a choice, which flushes what it chooses. All of that is wrong as soon as FZ is on. `a64_unknown(c, v)` hides a number that the compiler knows and costs nothing for others;
  `A64_HIDE(v)` hides any. Both name FPCR as something they read, so no operation moves across `a64_set_fpcr`. Vector operations with constants (`fcmgt v0.4s, v1.4s, #0.0`) need the same.
- **Registers in local variables** (`../passes`): all functions here read `c.fpcr` and the limits, and the comparisons write `c.n c.z c.c c.o`. Nothing else of the context is touched, but for `c.fpsr` with
  `A64_FLOAT_STATUS`.
- The header set takes the context by address. After it `nue_legacy/arm/a64/simd.h` includes `totk-pc-recomp/undef.h`, which takes its macros away.

## Tests

All of them passed in CI (`legacy-arm`) on Linux and Windows with x64 processors and on Linux with an ARM one, `native` on the latter; the Android compiler builds the library. No game has been through
this.

| Test | What it checks |
|---|---|
| `test_a64_float.cpp` | the model of `float_exact.h`: 469 known answers, results and flags (Dynarmic's of `FPToFixed.cpp`, `fp_min_max.cpp` and `a64.cpp`, and by hand from the manual's pseudocode for NaN, signed zeros, small numbers, halves, the ends of the integers, fused operations); the floating point of the machine itself in all four directions, over 480,000 pairs of numbers. Then `float.h` with numbers that the compiler knows, in all 32 modes |
| `test_a64_float_text.cpp` | the text of every kind of instruction, the refusals, all 256 numbers of `fmov` in both sizes |
| `a64/float` `known` | the same answers through the recompiler |
| `a64/float` `words` | each form of each instruction, 441 of them, in each of the 16 modes (32 where halves are), over the edges of the format, pairs of these and random numbers, and all 65536 halves: more than ten million questions, registers and flags as the model says, and FPSR untouched |
| `a64/float` `sequences` | 415 functions of up to 10 such instructions, in which the compiler sees where numbers come from |
| `a64/float` `functions` | distance, linear interpolation, a chain of comparisons with NaN, every condition after `fcmp` as a number and as a branch, a minimum by a branch, integer to float and back, an average over memory, a sine by fused steps, FPCR changed between two equal divisions |
| `a64/float` `cost_*` | long loops in each mode, whose time is the cost |
| `a64/float` `native` | the same words and sequences run by the machine itself, on Linux with an ARM processor, in each mode: what the model says is what a processor does, flags of FPSR included |
| `a64_float_status_*` | all of these but `native`, compiled with `A64_FLOAT_STATUS=1`: the flags are the model's |

The ARM machine of the CI has a later core than the A57, which itself nobody asked: the manual leaves nothing open in these instructions, so the two should not differ.
