# Third-party code in the PlayStation 2 modules (`src/legacy/ps2`)

What the family shares (decoder, recompiler, sound voice, renderer, discs) is in [THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree: in a `third_party/` folder of the module that uses it, or rewritten in C++ with its notice at the top of the file.

| Component | For | Origin | Licence |
|---|---|---|---|
| Play!: EE kernel, SIF and its services, DMA, timers, VIF, GIF, GS memory layouts and renderer, IPU, the I/O processor's kernel and libraries, SPU2, pads, memory cards | every module of the console; ported to NUE's interfaces | [jpd002/Play-](https://github.com/jpd002/Play-) `fcca0c4ad8dc6cbc4f182194a067247a9c564f7c`, `Source/` | BSD-2-Clause, (c) 2006-2026 Jean-Philip Desjardins |
| tests of the vector units | `tests/legacy/ps2/vu` | the same, `tools/VuTest` | BSD-2-Clause |
| what a shipped port expected of Sony's libraries | reference while writing `system` and `iop` | [open-goal/jak-project](https://github.com/open-goal/jak-project) `6e5d189a43ce09b9775fb9e3c9020c5f22061387`, `game/sce` | ISC |

## Read, not copied

PCSX2 `a8609264` (GPL-3.0+; its analysis of vector programs, `microVU_Analyze.inl` and `microVU_Flags.inl`, among the rest), DobieStation `68dd073e` and PS2Recomp `d21b8ac6` (GPL-3.0), paraLLEl-GS `e687f142` (LGPL-3.0): behaviour only. [ps2tek](https://github.com/PSI-Rockin/ps2tek) `1c916606` (no licence): documentation.

## For the owner to look at

1. **ps2sdk and gsKit are under the Academic Free License 2.0**, which is on neither of the order's lists: permissive, and held incompatible with the GPL family by the FSF. Nothing is copied. Numbers, names and structure layouts read there
   are facts, checked against Play! where both have them.
2. **The programs of ps2autotests** (ISC) are linked with ps2sdk: read from a checkout, not copied.
3. **Names and ordinals of the I/O processor's libraries** are listed in PCSX2 (GPL) and ps2sdk (AFL). NUE has its own table of the ones it implements.
4. **Pieces that exist only under the GPL or LGPL**, pending if an own version is not enough: PCSX2's corrections for single games (`GSHwHack.cpp`), its translation of Ethernet frames to sockets (`DEV9/Sessions`), paraLLEl-GS's
   exact rasteriser in compute shaders, PS2Recomp's 12 MB database of Sony's function signatures.
5. **Encrypted modules** (LOADFILE functions 4 and 5) need keys of the console: not supported, by rule.
