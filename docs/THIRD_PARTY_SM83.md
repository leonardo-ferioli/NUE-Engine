# Third-party code in the family module of the Game Boy

`src/legacy/sm83`. The consoles have registers of their own: [Game Boy](THIRD_PARTY_GB.md), [Game Boy Color](THIRD_PARTY_GBC.md).

## In the tree

Licence texts: `licenses/` of the part, and beside the code.

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| running a routine with its inputs as symbols: bank setters, calls into other banks, arguments behind a call, table jumps. Ported from Python and widened | `src/legacy/sm83/analyse`: `routine.*`, `tables.*`, `Walk::plausible` | [vs-sr-dev/gbkit](https://github.com/vs-sr-dev/gbkit) `1bdfdc9360686213c518d33cb2e21ee1269875e3`, `recomp/farcalls.py`, `recomp/tables.py` | MIT, (c) 2026 Samuele Voltan | no (tool) |
| rules for the ends of tables, rows of `JP`, addresses in memory, a pushed address before a jump, a bank that is compared with A. Written anew | `src/legacy/sm83/analyse`: `tables.*`, `pointers.*`, `walk_control.cpp` | [Xalcker/retrorecomp](https://github.com/Xalcker/retrorecomp) `83259f0e4c48f6c3b40ec7dbd3b399188dcbc37f`, `gb/src/gbrecomp/gbrecomp.c` | MIT, (c) 2026 Xalcker | no (tool) |
| toml++ (single header) | read from `src/legacy/mips/third_party/tomlplusplus` ([THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md)) through `nue_legacy_toml` | [marzer/tomlplusplus](https://github.com/marzer/tomlplusplus) `c4369ae` | MIT | no (tool) |

The run time, which is what a game contains (run loop, interpreter, operations, traces, the comparison), is NUE's own, written from [Pan Docs](https://github.com/gbdev/pandocs) `728441a` (CC0) and the notes on
[SameBoy](https://github.com/LIJI32/SameBoy) `ea667ad` (Expat) that the code names. So are the emitter and the code for memory. The lengths and cycles in `tests/legacy/sm83/test_isa.cpp` are facts of
[gbdev/gb-opcodes](https://github.com/gbdev/gb-opcodes) `376f61c` (CC0).

## Read, not copied

| What | For |
|---|---|
| [vs-sr-dev/gbkit](https://github.com/vs-sr-dev/gbkit) `1bdfdc9`, [Xalcker/retrorecomp](https://github.com/Xalcker/retrorecomp) `83259f0`, [arcanite24/gb-recompiled](https://github.com/arcanite24/gb-recompiled) `9150f87`, all MIT | the design of the emitter (the limits of 32 bytes and 1,500 instructions are retrorecomp's), of traces and of code in memory (gbkit's); the form `BB:AAAA` |
| [retrocast](https://github.com/retrocast/retrocast) `6c07db7` (GPL-3.0), [jitboy](https://github.com/sysprog21/jitboy) `418d1c5` (GPL-3.0), [mGBA](https://github.com/mgba-emu/mgba) `40d1a94` (MPL-2.0), [gambatte](https://github.com/pokemon-speedrunning/gambatte-core) `5a41a68` (GPL-2.0), [mstan/gbrecompiled](https://github.com/mstan/gbrecompiled) `b944502` (no licence), [GBDK](https://github.com/gbdk-2020/gbdk-2020) `1525ace` (its library: GPL-2.0 with a linking exception) | the notes before this module: what others do and how it is called. Nothing of theirs is here; the two banked calls in the tests have the form that GBDK documents, with NUE's text |

Fetched by CI at a fixed commit, never stored here ([src/legacy/sm83/ci](../src/legacy/sm83/ci/README.md)): [SingleStepTests/sm83](https://github.com/SingleStepTests/sm83) `f9c30210245dd691661db39f5ace022c465ecc2f` (MIT). The
suites for whole consoles are in the consoles' registers.

The programs in `tests/legacy/sm83` are NUE's own, as text; no ROM and no logo is in the repository. The results they are compared with come from a model of the processor in Python, written for this module and checked with the
vectors above.

## For the owner to look at

Nothing is pending for the processor. blargg's test ROMs (`retrio/gb-test-roms`) state no licence: a developer may run them on his machine; they are not used here.
