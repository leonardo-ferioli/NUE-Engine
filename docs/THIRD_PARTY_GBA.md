# Third-party code of the Game Boy Advance modules (`src/legacy/gba`)

What the family shares is in [THIRD_PARTY_ARM.md](THIRD_PARTY_ARM.md). Commits are the ones that were read on 2026-12-26. A row moves to "In the tree" with the package that
brings the code, its notice and its folder.

## In the tree

Nothing yet: the interfaces are NUE's own.

## To be brought in by the packages that need it

| Component | For | Origin | Licence |
|---|---|---|---|
| Hardware in C++: registers, scheduler, DMA, timers, BIOS calls, picture, sound, saves, clock | every module | [hoanglt1223/anygba](https://github.com/hoanglt1223/anygba) `6c9f1e600f6ffb9c9f63e91434d795a8537ff649` | MIT; the project says that it was written with AI help "from facts, not from code" of copyleft emulators |
| The whole console in one C header | picture, sound (second opinion) | [skylersaleh/SkyEmu](https://github.com/skylersaleh/SkyEmu) `c40cef7797143a37ae57dc771cd32899e02191f9`, without `src/gba_bios.h` | MIT |
| A replacement BIOS in ARM assembly | the meaning of each call | [Cult-of-GBA/BIOS](https://github.com/Cult-of-GBA/BIOS) `61158c3ca38e5742425c65ae3d7080c02f59df57` | MIT |
| Names and bits of registers | every module | [gbadev-org/libtonc](https://github.com/gbadev-org/libtonc) `a1db8cc580c7cab15b5b264c0ac67f733cc5edd7` | MIT |
| Tables of expected values: register masks, BIOS arithmetic, timers | tests | [mgba-emu/suite](https://github.com/mgba-emu/suite) `e6942030d25ffe3ba76c72b73a86da073ec857cc` | MIT |

## Studied and written anew

[mGBA](https://github.com/mgba-emu/mgba) `40d1a94` (MPL-2.0), [NanoBoyAdvance](https://github.com/nba-emu/NanoBoyAdvance) `55b5cf0` (GPL-3.0),
[libugba](https://github.com/AntonioND/libugba) `4143891` (its PC side LGPL-3.0), [mstan/gbarecomp](https://github.com/mstan/gbarecomp) `07cf15e` (PolyForm Noncommercial 1.0.0), the decompilations of `pret` and
others (no licence: numbers and layouts only). No file of them is copied.

## Questions for the owner

None of them stops the work.

1. **The header logo** (156 bytes) is Nintendo's, also inside test ROMs that are MIT. NUE's tests make their own images with zeros there; public test ROMs are fetched by the workflow and not
   committed. May they be committed?
2. `mstan/gbarecomp` forbids commercial use; it was treated as copyleft. It has the only public model of the wireless adapter in a recompiler: **pending** if a game needs it.
3. No BIOS of Nintendo's is in the tree or asked for. Four words and a checksum that games can read from it are numbers in the code.
