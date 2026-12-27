# Conformance of the PowerPC recompiler with what others wrote and measured

The tests next to this folder hold recompiled code against models that were written together with it. These hold it against something from outside: an interpreter, the rules of another
recompiler, and results of a console. Andrew Church's processor tests, which belong here too, have a folder of their own: [../achurch](../achurch/README.md).

| Test | Against | Where it runs |
|---|---|---|
| `nue_test_legacy_ppc_conformance_gekko`, `_gekko_exact` | pureikyubu's interpreter of the Gekko (CC0), with the options as they are and with `exact_single` | everywhere |
| `nue_test_legacy_ppc_conformance_cell` | known answers for the Cell after ps3recomp (MIT) | everywhere |
| `nue_test_legacy_ppc_conformance_decaf_recorded` | results recorded on a Wii U by decaf-emu (GPL: read from a checkout) | where `NUE_DECAF_TESTS` names it, otherwise skipped |
| `nue_test_legacy_ppc_conformance_decaf_reader` | the reader of those files, on two that it writes itself | everywhere |
| `nue_test_legacy_ppc_conformance_assembler` | the decoder's own text | everywhere |

"Everywhere" is Linux x64, Linux ARM64 and Windows x64 in CI: all of them passed there (`legacy-ppc`, run 52069825862), except `_decaf_recorded`, which was skipped. Outside code lies in
[../third_party](../third_party), with its licences.

## The 750 family against pureikyubu

`gekko/words.hpp` lists 1,775 instruction words: each of the 213 instructions of `Ext::Base` and `Ext::Paired` that both sides have, in every form with `o`, `.`, `l` and `a`, with operands
at random. Each word is a recompiled function and runs 300 times (532,500 runs) from registers and memory that `states.cpp` makes: random numbers, many from the edges, all four rounding
modes, all GQR formats. Then every register and all of memory have to be the interpreter's. A last case runs each instruction against the next one of the list on the other side, and wants
that to be noticed.

About 85 of 100 runs agree to the last bit. The rest are the differences of `gekko/differences.cpp`. An entry there excuses nothing: it computes what the architecture says, or what was
measured on a console, and the recompiled code has to give that. An entry that no longer turns up fails the test. In all of them pureikyubu is the one that differs:

| Instructions | pureikyubu |
|---|---|
| `divw divwu` without a result | leaves the register alone |
| `sraw` by 32 and more, or by 64 | takes 0x80000000 by 32 for exact (CA 0), and 64 for a shift (CA 1) |
| `crorc` | writes 1 into all bits before its own when the second operand is 0 |
| `mtspr` to XER | keeps reserved bits |
| `lswx` of 0 bytes | clears the register; the architecture leaves it open |
| `bcl bclrl bcctrl` that are not taken | does not write LR (below) |
| `fcmpu fcmpo` | writes the result into FPSCR; here no operation sets a status bit, and that is the one entry where the console is on its side |
| `mffs mcrfs mtfsf mtfsfi mtfsb0 mtfsb1` | shifts fields to wrong places, does not follow FEX and VX |
| `fmadd` and its family | rounds the product first |
| `fres frsqrte ps_res ps_rsqrte` | divides |
| `fctiw fctiwz` | cuts in every mode, does not saturate everywhere, leaves 0 in the upper word |
| the arithmetic of paired singles | leaves doubles in both halves |
| `fadd` and its family | gives the host's NaN; rounds twice where an operand is no single |
| `lfs`, `stfs` | converts instead of moving bits |
| `psq_l psq_st` | stores a NaN with the sign as the highest number, a negative denormal number as +0 |

Not compared: `divwo divwuo mullwo`, at which pureikyubu stops; `mfsr mfsrin mtsr mtsrin tlbie tlbsync`, at which recompiled code stops; `eciwx ecowx`, at which both do; `rfi`, which is the
bridge's. NI is off, because pureikyubu has none (`../float` varies it), and quantised accesses run in the nearest mode.

**LR of a branch that is not taken.** `bcl` with a condition that fails writes LR here, as Book I says, and does not in pureikyubu, Dolphin and decaf-emu. Andrew Church's routines do not look at it
either, so it is still true that nobody here has seen it on a console.

## The Cell after ps3recomp

3,297 answers for integer and condition-register instructions and 496 for floating-point ones: the rules and operands of ps3recomp's generator, computed when the test runs. Integer
results are compared with CA and CR0 of the 64-bit mode. Two of its rules are not taken as they are, and `cell/answers.hpp` has both answers side by side:

- `rlwinm` and `rlwimi` with a mask that goes round: the upper half holds the rotated word again. Book I says so, and `cell-ppu.s` saw it on a Cell; ps3recomp gives zeros, or leaves the old bits.
- `frsp` of a NaN: the last 29 bits become 0. ps3recomp keeps them.

51 answers are quotients that the architecture leaves open; they only have to leave the other registers alone.

## Results of a Wii U

decaf-emu's `tests/cpu/data/wiiu` holds 71,296 results of 83 instructions, recorded on the console. Its repository is under the GPL and nothing of it is here. To run the test:

```
git clone --depth 1 https://github.com/decaf-emu/decaf-emu
NUE_DECAF_TESTS=$PWD/decaf-emu ctest -R nue_test_legacy_ppc_conformance_decaf
```

**That has not been done with recompiled code yet**: CI has no checkout. What was done is a comparison of the 71,296 results with the definitions that the models of the tests implement
(exact arithmetic, one rounding, 25 bits of C, the estimate table, the quotient of a division by zero), in a script outside the repository: all of them agree. FPSCR is not compared
beyond its modes, because no operation sets its status bits here.

## The assembler

`src/legacy/ppc/asm/assemble.hpp`: `assemble("psq_l f1, -8(r4), 1, 5", address, word, &error)`, over the table of the decoder. It reads what `text()` writes: for each of the 437 instructions
of the four processors 200 random words, and 400,000 words of any 32 bits, go to text and back. Three things are lost on the way because the text does not show them: the `t` of `dstt` and
`dststt`, and bits that the table leaves open in `ldbrx`, `stdbrx` and `mtocrf`. The guests of the Cell and Wii U tests are written with it.
