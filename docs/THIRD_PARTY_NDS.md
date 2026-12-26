# Third-party code of the Nintendo DS modules (`src/legacy/nds`)

What the family shares is in [THIRD_PARTY_ARM.md](THIRD_PARTY_ARM.md). Commits are the ones that were read on 2026-12-26. A row moves to "In the tree" with the package that
brings the code, its notice and its folder.

## In the tree

Nothing yet: the interfaces are NUE's own.

## To be brought in by the packages that need it

| Component | For | Origin | Licence |
|---|---|---|---|
| A complete run time in C++: BIOS calls, registers, card, serial bus, 2D engine, geometry, sound, start state | every module | [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b4730f3fa1e815d9f4756d5dffc4612ab4` | MIT |
| Threads of the SDK, queue protocol, 2D and 3D in C++ | bridge, gfx | [matheus2x/ie3ogre-nds-recomp](https://github.com/matheus2x/ie3ogre-nds-recomp) `ec93aecafa7ecdaa7c30fd1c36ecfbc7cf3ebb4b`, without its `config/` (one game's functions) | MIT |
| Structures of the card image, backward compression (Rust, translated) | loader | [AetiasHax/ds-rom](https://github.com/AetiasHax/ds-rom) `417eefa0c5c55fda993d624eac8e7fc4cb298489`, without its Blowfish code, which needs a table of a console's BIOS | MIT |
| Hardware in one C header; which save chip a game has | gfx, audio, system | [skylersaleh/SkyEmu](https://github.com/skylersaleh/SkyEmu) `c40cef7797143a37ae57dc771cd32899e02191f9`; `src/nds_rom_database.h` carries a notice that the melonDS team relicensed that table under MIT for it | MIT |
| Names and bits of registers | every module | [devkitPro/libnds](https://github.com/devkitPro/libnds) `84e6082ce27c87ed218fb369a9944644aa2243a6` | zlib |

## Studied and written anew

[melonDS](https://github.com/melonDS-emu/melonDS) `068ef39` (GPL-3.0), [NDSModernRuntime](https://github.com/Asphaltian/NDSModernRuntime) `b3048a5` (GPL-3.0),
[ndsrecomp](https://github.com/RetroPortingToolKit/ndsrecomp) `cc687bb` (PolyForm Noncommercial, MIT and GPL parts: none brought, because several of the MIT files say that they follow melonDS),
the decompilations of `pret` (no licence: numbers and the order of steps only). GBATEK is the reference for the hardware; its text is not copied. No file of these is in the tree.

## Questions for the owner

None of them stops the work.

1. **Exact rasterizer** (which pixels an edge covers, interpolation along spans, anti-aliasing) and **exact lighting** are described nowhere but in GPL emulators. NUE's follow the public description and
   differ in edge pixels. **Pending**: measuring a console would close it.
2. **The wireless chip and the wireless manager**: complete models exist only under the GPL. NUE's chip is alone in the air.
3. **Encrypted secure areas** need a table of the console's BIOS: refused.
4. No BIOS, no firmware and no header logo of Nintendo's is in the tree or asked for.
