# AltiVec of the PowerPC recompiler: the vector unit of the Cell

What `src/legacy/ppc/recomp/vector_*.cpp` translate and `include/nue_legacy/ppc/altivec.h`, with the headers in `altivec/`, computes; where a result differs from the console; what the
tests of this folder check. The scalar instructions, which share the host with these, are in [float/README.md](../float/README.md).

## Translated

All 167 instructions of `Ext::Altivec`. `emitter.cpp` walks the table of instructions and fails when one is missing.

| Group | Notes |
|---|---|
| `vaddubm` ... `vsubsws`, `vaddcuw vsubcuw`, `vavg* vmax* vmin*`, `vcmp*` with `.`, `vsl[bhw] vsr[bhw] vsra[bhw] vrl[bhw]`, `vand vandc vor vnor vxor vsel` | `.` sets CR6: all, none |
| `vmule* vmulo*`, `vmladduhm vmhaddshs vmhraddshs`, `vmsum*`, `vsum4* vsum2sws vsumsws` | with `vupkhpx vupklpx`, the 24 that the Xbox 360 does not have. A sum is cut once, at the end |
| `vmrg* vsplt* vperm vsldoi vsl vsr vslo vsro`, `vpk* vupk*` | |
| `vaddfp vsubfp vmaddfp vnmsubfp vmaxfp vminfp`, `vcmp*fp` with `.`, `vrfi*`, `vcfsx vcfux vctsxs vctuxs` | below |
| `vrefp vrsqrtefp vlogefp vexptefp` | the processor's tables, to the last bit |
| `lvx stvx`, `lvebx lvehx lvewx` and stores, `lvlx lvrx stvlx stvrx`, their `l` forms, `lvsl lvsr` | below |
| `mfvscr mtvscr` | NJ and SAT; the other bits of VSCR are 0 |
| `dst dstst dss` | hints. Nothing is written, as the Cell does nothing |

**The text.** An instruction is one assignment of a whole register, `ctx.v3 = ppc_vperm(ctx.v4, ctx.v5, ctx.v6);`: the function has the instruction's name, and the operands stand in the
assembler's order, numbers as template arguments. Everything on the right only reads, so a register can become a local by its name.

**The registers** hold their 16 bytes in reverse, as in the Xbox 360 recompiler: 32-bit lanes are native, and a load or store turns the bytes around with one shuffle.

**SAT.** Every instruction that saturates sets VSCR[SAT] when it cut a result. In a program without a single `mfvscr` nobody can see it: the text then says `kPpcNoSat` in the place of
`ctx.vscr`, and nothing is computed for it. `shows_sat()` in `recomp/vector_text.cpp` looks for the instruction in the program's code.

**Two units, one host.** The vector unit rounds to the nearest whatever FPSCR says, and with VSCR[NJ], which every thread of the console starts with, denormal numbers count as 0 on the
way in and out. The scalar unit follows FPSCR and computes with them. `ppc_vectorFlushMode(ctx.fpscr, ctx.vscr);` gives the host to the vector unit; it is written before instructions whose
result depends on the mode, where the text does not show that the host is there already. After it the flush bits of `ctx.fpscr.csr` are set and the rounding mode in there is still the
scalar unit's, so `disableFlushMode()` brings all of it back. What does not depend on the mode (the estimates, `vctsxs`, `vctuxs`, `vrfin`, `vrfiz`, everything on integers) switches nothing.
A bridge gives a new thread `ctx.vscr = kPpcNonJava`.

**One rounding.** `vmaddfp` and `vnmsubfp` round once. With `-mfma`, and on ARM64, that is one instruction of the host. Without it the product is exact in double, and only when the sum in
double ends exactly between two singles, or is smaller than every ordinary single, another function finds the right side (rounding to odd): about 25 instructions instead of a call of
`fma()` for each lane, and right.

**Unaligned accesses.** The Cell loads 16 bytes across two blocks with `lvlx`, `lvrx` and `vor`, and stores them with `stvlx` and `stvrx`. `recomp/vector_pairs.cpp` finds the two that belong
together, up to 32 instructions apart and up to 8 for a store, and the code does them with one access when the addresses are 16 apart, which it asks at run time; otherwise the parts are
joined as the guest does. No pair reaches across a jump target, a jump, a call, a barrier, a store (a load for stores), or a change of its registers.

**Memory.** Accesses at or above `slow_above` go to the hooks: a block as two times 8 bytes, a single element in its own size, a part that is stored byte by byte. `ordered_memory` holds
for vectors too. `lvrx` of an aligned address touches no memory, as on the console.

## Options

`exact_single`, `fused_madd`, `exact_estimates` and `skip_flush_mode` mean what they mean for scalar instructions. With `exact_single` the four instructions of arithmetic give every bit, NaNs
too; `fused_madd = false` rounds the product before the sum; `exact_estimates = false` divides, and asks the library for logarithm and power, which is more precise and for the last two
slower; with `skip_flush_mode` the host stays in whatever mode it is in: NJ is without effect, and a rounding mode that the guest writes to FPSCR reaches vectors too.

## Where a result is not the console's

With the options as they are, and exact with `exact_single`:

1. **Which NaN** `vaddfp vsubfp vmaddfp vnmsubfp` give. The console gives the first of A, B, C, made quiet and with its own sign, and 0x7FC00000 for an invalid operation. The host picks
   another of several, gives a negative one on x86-64, and `vnmsubfp` changes the sign of a NaN. All other instructions give the console's NaN always.
2. **A sum of a product just under the smallest ordinary number, with NJ.** The console makes it 0 when it is denormal before rounding, x86-64 when it still is after it.

With any option:

3. **`vsl` and `vsr` with different counts in the bytes of B.** The architecture leaves the result open; here the last byte counts.
4. **The other elements of `lvebx lvehx lvewx`** are open in the architecture. They get what lies around the element in its block, and 0 behind a hook.
5. **The estimates come from an Xbox 360**, whose cores are of the Cell's family. On a Cell only the bounds of Andrew Church's test were available; they hold.
6. **SAT across programs.** Each program is asked by itself whether it has an `mfvscr`. One that has none does not set SAT for another one, such as a module of the game, that reads it.
7. **`fcfid` right after vector code** rounds to the nearest when FPSCR says otherwise: `recomp/float_convert.cpp` does not count it among the instructions that depend on the mode.
8. **HID1[grap_mode]**, a mode of the processor that no program can set, is not there.

## The tests

All of them ran and passed in CI on Linux x64, Linux ARM64 and Windows x64 (`legacy-ppc`, run 52059928323); the two with `-mfma` are for x86-64 only. The model on numbers at random is a
comparison with our reading of the architecture; what was seen on a console are the 367 results of `cell_results.hpp`, and nobody here ran anything on one. For Android nothing of this is
compiled: the recompiler belongs to the development machine, and no module there includes `altivec.h` yet. How fast the code is was not measured.

| Test | What |
|---|---|
| `nue_test_legacy_ppc_altivec_values` | one guest with every instruction that computes, with every number it can have, and with the result over each operand: 142 instructions in 988 functions, more than half a million runs. Compared with a model written from the architecture, element by element in the guest's order (`model*.hpp`; floats on integers with `../float/soft.hpp`): the edges of each size of element, floats of every kind, numbers at random, with and without NJ, in two modes of FPSCR; all registers, CR, VSCR and FPSCR. Then: the code of each instruction against the model of every other one, to see that these operands tell them apart; sums that two roundings would get wrong; 367 results of a real Cell (`cell_results.hpp`); vector and scalar code in turns, FPSCR and VSCR written in between, across calls |
| `..._exact` | the same with `exact_single`, where nothing is excused |
| `..._fast` | with the options that give exactness up |
| `..._fma`, `..._exact_fma` | x86-64: compiled with `-mfma` |
| `..._memory`, `..._memory_slow` | every load and store at each of the 16 places of a block, twice over; pairs of parts at 256 combinations of places, any two addresses, and seven ways in which two parts do not belong together. `_slow` on a device behind the hooks as well, whose accesses are counted, and with `ordered_memory` |
| `..._emitter` | the text: every instruction under every mix of options, SAT, where the mode is switched, which parts are joined |
| `..._estimates` | results recorded on hardware (rexglue-sdk), in every place of a register; vector against scalar form; the bounds of the architecture |

The model itself is held against the 367 results of the Cell in each run.

Sources of what goes beyond the architecture: Andrew Church's `cell-ppu.s` ("No copyright is claimed on this file"), validated by him on a Cell; rexglue-sdk (BSD-3-Clause) for the estimates.
