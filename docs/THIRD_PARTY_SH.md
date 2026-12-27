# Third-party code in the SuperH family module and the modules it shares

`src/legacy/sh`, `src/legacy/machine`, `src/legacy/m68k`, `src/legacy/chd`. The consoles have registers of their own: [Dreamcast](THIRD_PARTY_DREAMCAST.md), [Saturn](THIRD_PARTY_SATURN.md); the 8-bit ones are in
[THIRD_PARTY_SM83.md](THIRD_PARTY_SM83.md).

## In the tree

Licence texts: `licenses/` of the module, and beside the code.

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| table of the instructions (patterns, spelling, what is left in T) | `src/legacy/sh/isa/table.inc`, made from it by a script; names and flags are NUE's | [shared-ptr/sh_insns](https://github.com/shared-ptr/sh_insns) `d279fa0`, `sh_insns.cpp` | MIT, (c) 2015-2017 Oleg Endo | no (tool, interpreter) |
| toml++ (single header) | read from `src/legacy/mips/third_party/tomlplusplus` ([THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md)) through `nue_legacy_toml` | [marzer/tomlplusplus](https://github.com/marzer/tomlplusplus) `c4369ae` | MIT | no (tool) |

`src/legacy/machine` came from `src/legacy/mips` (guest time, devices), which is NUE's own. The shape of the run time and of the tool too.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree.

| Component | For | Origin | Licence |
|---|---|---|---|
| exact model of `fipr`, `ftrv`, `fsca`, `fsrra` | `src/legacy/sh/third_party/sh4fpu`, unchanged but for its includes | [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/devices/cpu/sh/sh4fpu.cpp`, `sh4fpu.h` | MIT by the files' own headers (Stefanos Kornilios Mitsis Poiitidis, R. Belmont) |
| recognition of jump tables, seeds, literals that change | `analyse/`, a port from Python | [callumjenkins/saturn-recomp](https://github.com/callumjenkins/saturn-recomp) `a7dfd0329533ad20d6918a51d0ea52b1cca812e5`, `src/saturnrecomp/recomp/discover.py`; [vs-sr-dev/saturnkit](https://github.com/vs-sr-dev/saturnkit) `3e03fb9f838b229d959f9f15f31b49fafbce4c04`, `recomp/discover.py` | MIT, Samuele Voltan, Callum Jenkins |
| the shape of one inline function for each instruction | `ops/`, `emit/` | [DCRecomp/BlueStingerRecomp](https://github.com/DCRecomp/BlueStingerRecomp) `13b7b8f`, `translator/`, `runtime/cpu/sh4_ops.h` | MIT |
| small programs with expected results | `tests/legacy/sh`, written again for the test's assembler | [sconus/saturn-recomp](https://github.com/sconus/saturn-recomp) `1ed1a6e1bfb540e9d70426e370dc1d67da8714bd`, `tests/sh2`, `tests/recomp` (not `slot_pcrel.s`, which is wrong) | MIT, Serge Conus |
| 68000 | `src/legacy/m68k/third_party/musashi`, with the generated `m68kops` files | [kstenerud/Musashi](https://github.com/kstenerud/Musashi) `313ebf1bd9f4d0d93341eb5ce21fd8a119e9dbdd` | MIT; its folder `softfloat/` has SoftFloat 2b's own terms |
| compressed disc images | `src/legacy/chd/third_party/libchdr` | [rtissera/libchdr](https://github.com/rtissera/libchdr) `72db197` | BSD-3-Clause; inside: LZMA SDK (public domain), miniz (MIT), Zstandard (BSD-3-Clause), dr_flac (public domain or MIT-0): one row each |

## Read, not copied

| What | Why not |
|---|---|
| [phobos665/dream-recomp](https://github.com/phobos665/dream-recomp) `51ca276`, [danielgomesvieira2000/dreamcomp](https://github.com/danielgomesvieira2000/dreamcomp) `2f7b7c3`, [sp00nznet/dcrecomp](https://github.com/sp00nznet/dcrecomp) `3c60e6f`, [tmcleroy/fighters-megamix-recomp](https://github.com/tmcleroy/fighters-megamix-recomp) `15f1a97` with satrecomp `c252cbc`, [flyinghead/flycast](https://github.com/flyinghead/flycast) `b515623`, [StrikerX3/Ymir](https://github.com/StrikerX3/Ymir) `e12c868` | GPL: behaviour and design only; what NUE needs of them is written again |
| [sonsegajp/SaturnRecomp](https://github.com/sonsegajp/SaturnRecomp) `26c9715` | no licence |
| [CodaLilitari/katana-recomp](https://github.com/CodaLilitari/katana-recomp) `ded8f8b` | Apache-2.0 with an added condition about its credits: design only. If something is ported, `NOTICE` goes in whole |

Fetched by CI at a fixed commit, never stored here: [SingleStepTests/sh4](https://github.com/SingleStepTests/sh4) `48975cb` (MIT; its data was produced by running Reicast). GCC, binutils and QEMU are used as programs, from the
runner's packages.

## For the owner to look at

1. **MAME as a whole is GPL-2.0**, and says itself that single files may be under less restrictive terms. Only files whose own header says MIT or BSD-3-Clause are taken, with that header and the commit.
2. **callumjenkins/saturn-recomp**: its README says that the origin of the saturnkit code was not audited. Its optional file `vdp1_raster_gpl.inc` is GPL and stays out.
3. **An interpreter for code that was not known at build time.** The same question as for the MIPS consoles ([THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md), 3): the module exists as the reference of the tests, and
   whether a game may fall back on it by default is the owner's decision. The Game Boy cannot do without one, and has it.
4. **DreamcastRecompiled** ([Duw0ng/DreamcastRecompiled](https://github.com/Duw0ng/DreamcastRecompiled) `acdaaac`) says MIT, but its hardware code names flycast as its model. Not used.
