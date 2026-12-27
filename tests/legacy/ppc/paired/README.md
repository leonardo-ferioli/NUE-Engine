# Paired singles and quantised loads and stores of the PowerPC recompiler

What `src/legacy/ppc/recomp/{paired,quantized}.cpp` translate and `include/nue_legacy/ppc/paired.h` computes, for GameCube, Wii and Wii U; where a result differs from the consoles; what the
tests of this folder and of `../quantized` check. The scalar instructions, which share the registers, are in [float/README.md](../float/README.md).

## Translated

All 38 instructions of `Ext::Paired`. `emitter.cpp` walks the table of instructions and fails when one is missing.

| Group | Notes |
|---|---|
| `ps_add ps_sub ps_mul ps_div`, `ps_muls0 ps_muls1`, with `.` | in double on both halves at once, then one rounding to single |
| `ps_madd ps_msub ps_nmadd ps_nmsub`, `ps_madds0 ps_madds1` | rounded once. The sign changes after rounding |
| `ps_sum0 ps_sum1` | the half that is only copied keeps every bit, a signalling NaN too |
| `ps_res ps_rsqrte` | the tables of `fres` and `frsqrte`; `ps_rsqrte` cuts the fraction to that of a single and keeps the exponent |
| `ps_neg ps_abs ps_nabs ps_mr ps_sel ps_merge00` to `11` | bits. -0 counts as 0 in `ps_sel`, a NaN as less |
| `ps_cmpu0 ps_cmpo0 ps_cmpu1 ps_cmpo1` | into any field, the first half with all its bits |
| `dcbz_l` | 32 bytes. At or above `slow_above`, where the locked cache of GameCube and Wii is, the hook `store` gets four times 8 bytes of 0 |
| `psq_l psq_st`, with `x`, `u`, `ux` | below |

**The registers.** `PPCFRegister` holds both halves as doubles, and `PPCPair` is the same 16 bytes as one vector. A statement reads and writes a register as a whole, by its name:
`ctx.f3 = ppc_ps_madd(ctx.f4, ppc_ps_both0(ctx.f5), ctx.f6);`.

**One rounding.** `ps_madd` looks for the results that lie exactly between two singles with four instructions for both halves, and only then calls `ppc_settle_madd` of `float.h`. With
`-mfma`, and on ARM64, the sum of the product is one instruction of the host. Without it the product of two singles is exact in a double, so a multiplication and an addition give the
same: paired code does not need `-mfma` to be right, and calls the library's `fma()` only to settle one of those rare results, or with `exact_single`.

**Quantised loads and stores.** A pair is one access of twice the size: a hook sees it whole. A load of floats moves bits, whatever the host's mode; a store of floats cuts what a
single has no place for and writes 0 with its sign for a denormal number. Integers are clamped and cut; a NaN is stored as the limit on the side of its sign. Three forms of text:

| When | Text |
|---|---|
| the analysis has proved that nobody writes the GQR (`Unit::gqr_known`), and `static_gqr` is on | type and scale from the option `gqr`: `PPC_PSQ_LOAD_AS(int16_t, 8, 0, ea)` |
| GQR0 | the register is read each time, and the case of floats stands in place: `PPC_PSQ_LOAD_FLOAT` |
| any other | the register is read each time, in a function: `PPC_PSQ_LOAD` |

Stores that the analysis proves to go to the write-gather pipe (`Unit::pipe_stores`) become `PPC_PIPE_U8` to `U64` of the finished value, or `PPC_PSQ_PIPE`. The others compare the address
with `gather_pipe` where they are above `slow_above` anyway, and append to `ctx.pipe` as well: both values, at the same address.

**For the passes** (`src/legacy/ppc/passes`). A register that is written stands left of the `=` as a whole, and everything on the right only reads, so `ctx.f3` can become a local
`PPCFRegister` by its name. `ppc_exact_ps_*(ctx, ...)` reads FPSCR in the context and no register. The `PPC_PSQ_*` macros need the context for the hooks and the pipe only. What
float/README.md says of functions that write FPSCR holds for pairs too.

## Options

`exact_single`, `fused_madd` and `exact_estimates` mean here what they mean for scalar instructions. `fused_madd = false` drops the look for halfway results, so a sum is rounded twice.

## Where a result is not the console's

With the options as they are, and exact with `exact_single`:

1. **Which NaN** an operation gives: float/README.md, 1.
2. **A first half that is no single**, left there by a double-precision instruction. Arithmetic then rounds twice, and takes all bits of C where the console takes 25. What only moves the
   value keeps it, where the console rounds it on the way to a first half and cuts it on the way to a second one. IBM calls such code an error; compilers do not make it.
3. **A result just under the smallest ordinary single while NI is on**: float/README.md, 3.

With any option:

4. What the scalar instructions share: NI on an ARM64 host reads denormal doubles as 0, no operation sets a status bit of FPSCR, `ps_cmpo` is `ps_cmpu`.
5. **The types 1, 2 and 3** of a GQR are invalid. They do what 0 does; nobody here knows what the console does.
6. **HID2** is not looked at: paired singles and quantised accesses work also while a program has PSE or LSQE off, where the console raises an exception. The systems turn both on at the
   start and leave them on.
7. **What the processor remembers beyond the bits.** After a move of a double that is too small for a single, `stfs` on the console stores the smallest ordinary single while `stfd` stores
   0; the high word of an `lfd` can end up in the second half, depending on what is in the pipeline (both seen by Andrew Church). Neither happens here.
8. **A denormal single that only moves while NI is on** stays as it is. It was measured with NI off only. Not measured either: a first half between two denormal singles on its way to a
   second half (cut here), and a double beyond the singles in a quantised store to an integer (clamped here).

## What clang makes of it

Reasoned from the source and the compiler's rules, not measured. A product of two matrices is 8 `ps_muls` and 24 `ps_madds`. With `-mfma` one `ps_madds0` is a load that doubles the half
of C, the fused operation, three vector instructions with a test and a branch that is not taken, and two conversions: about ten instructions for two products and two sums. The running sum
stays in a vector register from one to the next. The register is written and read in 16 bytes, so nothing waits for two halves written one by one, except where a scalar `lfs` or `fadds`
fills both halves right before a paired instruction, with registers in the context. A `psq_st` of floats after a paired operation needs no conversion, because clang sees that the pair
comes from two singles.

## Missing, and accepted without effect

None of the 38 instructions is missing. HID2 and the status bits of FPSCR have no effect (4 and 6 above). In ARM64 programs for Android the header is used as on Linux, and nothing has been
compiled with it there: the recompiler and its tests belong to the development machine.

## The tests

All of them ran and passed in CI on Linux x64, Linux ARM64 and Windows x64 (`legacy-ppc`, run 52053773997). Nothing was compared with a console here: what the
consoles do comes from the sources below.

| Test | What |
|---|---|
| `nue_test_legacy_ppc_paired_gekko`, `_espresso` | recompiled code against `model.hpp`: which half goes where, with the integer arithmetic of the scalar tests for each half. Pairs of 28 and triples of 14 edge values, other ones in the second half than in the first, and numbers at random, in the four rounding modes with and without NI; all registers with both halves, CR and FPSCR are compared. Sums made to end between two singles: the test counts how often two roundings would be wrong. The code of each instruction against the model of every other one, which has to fail. Then `known.cpp`: what Andrew Church's test expects of these instructions, estimates included; what `lfs`, `fadds`, `lfd` and `fmr` do to the second half; a product of two 4 by 4 matrices; one product in two rounding modes in a row; `dcbz_l` |
| `nue_test_legacy_ppc_paired_exact_gekko`, `_exact_espresso` | the same with `exact_single`, where nothing is excused, and with first halves that are no singles |
| `nue_test_legacy_ppc_paired_fast_gekko` | `fused_madd` and `exact_estimates` off |
| `nue_test_legacy_ppc_paired_fma_espresso` | compiled with `-mfma`; x86-64 only |
| `nue_test_legacy_ppc_paired_emitter` | the text: every instruction under every mix of options; formats, pipe, update |
| `nue_test_legacy_ppc_quantized_gekko` | every type (the invalid ones too), all 64 scales, W 0 and 1, all eight GQRs, at every distance from a boundary, in the modes of FPSCR, against `quantized/model.hpp`: all bytes for loads, values around each limit for stores, NaNs, infinities, denormal numbers. Then Church's results, every form of the address, a GQR that the guest writes (912 and up), the widths and values that the hooks get, and the bytes that arrive in the pipe |
| `nue_test_legacy_ppc_quantized_espresso` | the same without `slow_above`, and GQRs written through 896 and up |
| `nue_test_legacy_ppc_quantized_ordered` | the same with `ordered_memory`: pairs at addresses where ARM64's ordered instructions would fault |
| `nue_test_legacy_ppc_quantized_fixed` | one guest recompiled with `static_gqr` on and off, where the test itself says which GQRs are known and which stores go to the pipe: the same memory, registers, hooks and pipe. A loop over a list of points |
| `nue_test_legacy_ppc_quantized_static` | the same guest through `nue_ppc_recomp`. Until its analysis fills `Unit::gqr_known` and `pipe_stores`, both forms read the registers |

Sources of what goes beyond the architecture: Andrew Church's `ppc750cl.s` (ran on a Wii U; "No copyright is claimed on this file"); the rules of the Tekken Tag Tournament 2 port (MIT),
except that it stores a NaN as 0, where the console was seen to store a limit.
