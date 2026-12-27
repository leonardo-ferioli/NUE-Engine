# Scalar floating point of the PowerPC recompiler

What `src/legacy/ppc/recomp/{float,float_convert}.cpp` translate and `include/nue_legacy/ppc/float.h` computes, where a result differs from the consoles, and what the tests of this
folder check. Loads and stores are in [integer/README.md](../integer/README.md); how they convert is here.

## Translated

Every floating-point instruction of `Ext::Base` and `Ext::Ppc64`. `emitter.cpp` walks the table of instructions and fails when one is missing.

| Group | Notes |
|---|---|
| `fadd fsub fmul fdiv fsqrt`, with `s` and `.` | the host's operation; for `s` one rounding to single after it |
| `fmadd fmsub fnmadd fnmsub`, with `s` and `.` | rounded once, also the `s` forms (below). The sign changes after rounding and not before it |
| `fres frsqrte` | the tables of each processor: 32 pieces of a line on the 750 family, 128 and 16 numbers on the Cell |
| `frsp`, `fctiw fctiwz fctid fctidz`, `fcfid` | in the mode of FPSCR[RN]; what does not fit becomes the nearest integer that does, a NaN the lowest. Above the word: `0xFFF80000`, or `0xFFF80001` when a negative number became 0, on the 750 family; the sign on the Cell |
| `fmr fneg fabs fnabs fsel`, `fcmpu fcmpo` | |
| `mffs mtfsf mtfsfi mtfsb0 mtfsb1 mcrfs` | RN is the host's rounding mode; NI on the 750 family makes denormal results 0; the other bits are kept as written, with FEX and VX following from them. Bit 20 and, on the Cell, NI stay 0 |
| `.` forms | CR1 gets the first four bits of FPSCR: what the guest wrote there |

On the 750 family a single-precision result goes to both halves of the register and a double-precision one, a conversion to an integer and a move to the first half only, as measured there.

**Denormal numbers.** The Cell's scalar unit computes with them and its vector unit does not. `scalar_mode(e)` and `vector_mode(e)` (`recomp/float_mode.hpp`) write the switch of the
host's mode where the text before does not show that it is there already. `ppc_from_single` and `ppc_to_single` (`lfs`, `stfs`) work on bits, so they need no switch and hold in either
mode; `stfs` of a number that no single holds cuts it, as the architecture says. The 750 family has one unit: `ppc_write_fpscr` sets the host when the guest writes FPSCR. A
bridge that starts a thread with the system's FPSCR calls `ppc_write_fpscr(ctx, value, ~0u)`.

**One rounding.** `a * c + b` in double and then to single differs from one rounding only when the double lies exactly between two singles. `ppc_fmadds` looks for that, finds out on which
side the exact sum is (the error of the product and of the sum, by TwoSum and one more fused operation) and moves the double one step to that side: rounding to odd, paid for only
where it matters. It holds for denormal singles, whose halves are elsewhere, for operands that are no singles, and in the four modes.

## Options

| Option | Default | |
|---|---|---|
| `exact_single` | off | on: `ppc_exact_*`, every result to the last bit. Costs a few tests in each operation |
| `fused_madd` | on | off: the product is rounded before the sum. On needs `-mfma` on x86-64, or each one is a call of `fma()`. `exact_single` implies it |
| `exact_estimates` | on | off: `1 / x` and `1 / sqrt(x)`, more precise than the console's |
| `skip_flush_mode` | off | on: the Cell's code never switches the host |

## Where a result is not the console's

With the options as they are:

1. **Which NaN.** An operation without a result gives a NaN with the sign that the host gives it (negative on x86-64); the consoles' is positive. Of several NaN operands the consoles
   take the first in the order A, B, C, the host another one (ARM64 a signalling one before a quiet one), and `fnmadd` and its like change the sign of a NaN, on ARM64 `fmsub` that of
   a NaN in B too. *Exact with `exact_single`.*
2. **Single-precision instructions on numbers that are no singles.** `fadds fsubs fmuls fdivs fsqrts` round twice then. `fmuls` and `fmadds` of the 750 family take 25 bits of C, here
   all. The Cell gives a NaN for a finite operand of 2^128 or more, and `fdivs` leaves a double there; here the numbers are computed. *Exact with `exact_single`.* Code
   that keeps its floats in single-precision instructions and `lfs` never has such an operand.
3. **A result just under the smallest ordinary number while NI is on** (750 family). The console makes it 0 when it is denormal before rounding, x86-64 when it still is after it.
   *Exact with `exact_single` for single-precision results.* For double-precision ones it stays: a result within 2^-1075 of 2^-1022.

With any option:

4. **NI on an ARM64 host** also reads denormal doubles as 0 (operands of the consoles are left alone). Denormal singles are ordinary doubles in a register and not concerned.
5. **The status bits of FPSCR** (FPRF, FR, FI, the exceptions) are never set by an operation. So `mffs` and CR1 after a `.` form show what was written, and enabled exceptions do not
   come: an operation that would leave its target alone and trap gives its result.
6. **`stfs` of a double too small for a denormal single**: the architecture leaves the stored word open. Here it has the bits that the 750 family stores.
7. **`fres` of the 750 family beyond the singles**: 0 from 2^128 on, the largest single below 2^-149. Andrew Church's test does not go there; Dolphin gives the same.
8. **The upper word of `mffs`** on the Cell is 0; it is open in the architecture. On the 750 family it is `0xFFF80000`.
9. **The Cell's estimates** come from an Xbox 360, whose processor has the same unit. RPCS3 has the same 128 numbers for `fres` and another end of its range: it gives 0 from 2^128 on,
   here results go on down to 2^-150.
10. **Around a write of FPSCR** clang moves arithmetic whose operands are local variables, because to it the control register has nothing to do with them. `ppc_write_fpscr` holds
    back what works on registers in the context; see "for the passes".
11. **Not measured by anybody we know of**, and so a guess also with `exact_single`: on the Cell a number of 2^128 or more together with an infinity in a single-precision instruction
    (a NaN here), and `fsqrts` of such a number (its root, rounded).

**For the passes** (`src/legacy/ppc/passes`): in a function whose text contains `ppc_write_fpscr(` or `ppc_set_fpscr_bit(`, the floating-point registers have to stay in the context.
Otherwise the compiler takes two divisions of the same numbers in two rounding modes for one: `modes.cpp` caught it doing that with registers in the context, before the write named
the context's address.

## The tests

All of them ran and passed in CI on Linux x64, Linux ARM64 and Windows x64 (`legacy-ppc`, run 52050201922), about two million comparisons for the 750 family and one million for the
Cell in each configuration. For Android nothing of this is compiled: the recompiler belongs to the development machine, and no module there includes `float.h` yet. Nothing was compared
with a console here. No test runs scalar and vector code in turn: the vector instructions are another package's, so `cell_units` in `modes.cpp` sets the vector unit's mode itself.

| Test | What |
|---|---|
| `nue_test_legacy_ppc_float_750`, `_cell` | recompiled code against `reference.hpp`, a model on arithmetic with integers of 256 bits (`soft.hpp`) that uses nothing of the host's floating point. All pairs of 66 edge values, all triples of 23, and numbers at random, in the four rounding modes, for the 750 family with and without NI; all registers with both halves, CR and FPSCR are compared. Operands made so that the double falls between two singles: the test counts how often two roundings would be wrong and wants thousands. FPSCR from 60 states per instruction, and after each the host's own mode. Then `known.cpp`, what others saw on the consoles, and `modes.cpp`: one division in four modes in a row, `lfs` and `stfs` of any bits in any mode, the Cell's two units, NI, an FPSCR that goes to memory and back |
| `nue_test_legacy_ppc_float_exact_750`, `_exact_cell` | the same with `exact_single`, where nothing is excused |
| `nue_test_legacy_ppc_float_fast_750`, `_fast_cell` | the options that give exactness up |
| `nue_test_legacy_ppc_float_estimates` | both tables of the 750 family at every step against Andrew Church's (`church.hpp`), and how good all four estimates are |
| `nue_test_legacy_ppc_float_emitter` | the text: every instruction under every mix of options, which half is written, where the mode is switched |

Without `exact_single` the model says for each result whether its bits are promised, any NaN, or nothing: the first three differences above and no other.

Sources of what goes beyond the architecture: Andrew Church's `ppc750cl.s` (ran on a Wii U) and `cell-ppu.s` (on a Cell), "No copyright is claimed on this file"; the programs of
dolphin-emu/hwtests for NI (read, not copied); rexglue-sdk's recorded estimates.
