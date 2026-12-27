# Third-party code in the family module of the Game Boy

`src/legacy/sm83`. The consoles have registers of their own: [Game Boy](THIRD_PARTY_GB.md), [Game Boy Color](THIRD_PARTY_GBC.md).

## In the tree

Nothing from outside but toml++ (MIT), read from `src/legacy/mips/third_party/tomlplusplus` ([THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md)) by the tool. The processor is written from
[Pan Docs](https://github.com/gbdev/pandocs) `728441a` (CC0) and the notes on [SameBoy](https://github.com/LIJI32/SameBoy) `ea667ad` (Expat) named in the code; the lengths and cycles in `tests/legacy/sm83/test_isa.cpp` are
facts of [gbdev/gb-opcodes](https://github.com/gbdev/gb-opcodes) `376f61c` (CC0).

## To be brought

| Component | For | Origin | Licence |
|---|---|---|---|
| symbolic summaries of routines: bank setters, far calls, arguments behind a call, table jumps | `analyse/`, a port from Python | [vs-sr-dev/gbkit](https://github.com/vs-sr-dev/gbkit) `1bdfdc9360686213c518d33cb2e21ee1269875e3`, `recomp/farcalls.py`, `tables.py` | MIT |

## Read, not copied

[retrocast](https://github.com/retrocast/retrocast) `6c07db7` (GPL-3.0), [jitboy](https://github.com/sysprog21/jitboy) `418d1c5` (GPL-3.0), [mGBA](https://github.com/mgba-emu/mgba) `40d1a94` (MPL-2.0),
[gambatte](https://github.com/pokemon-speedrunning/gambatte-core) `5a41a68` (GPL-2.0), [mstan/gbrecompiled](https://github.com/mstan/gbrecompiled) `b944502` (no licence). Under MIT, read for their design:
[Xalcker/retrorecomp](https://github.com/Xalcker/retrorecomp) `83259f0`, [arcanite24/gb-recompiled](https://github.com/arcanite24/gb-recompiled) `9150f87`.

Fetched by CI at a fixed commit, never stored here: [SingleStepTests/sm83](https://github.com/SingleStepTests/sm83) `f9c3021` (MIT), [mooneye-test-suite](https://github.com/Gekkio/mooneye-test-suite) `31510e1` (MIT).

## For the owner to look at

Nothing is pending for the processor. blargg's test ROMs (`retrio/gb-test-roms`) state no licence: a developer may run them on his machine; they are not used here.
