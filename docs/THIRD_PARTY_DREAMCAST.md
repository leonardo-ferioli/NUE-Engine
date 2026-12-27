# Third-party code in the Dreamcast's modules

`src/legacy/dreamcast`. What the family shares is in [THIRD_PARTY_SH.md](THIRD_PARTY_SH.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree.

| Component | For | Origin | Licence |
|---|---|---|---|
| envelope tables, ADPCM, the effect processor | `audio/`, adapted | [mamedev/mame](https://github.com/mamedev/mame) `d9c2ae35527f15aa2ed5a93edc0d92a0a6871ace`, `src/devices/sound/aica.cpp`, `aicadsp.cpp` | BSD-3-Clause by the files' own headers (ElSemi, Deunan Knute, R. Belmont) |
| the tile accelerator's stream, texture layouts | `gfx/`, adapted | the same, `src/mame/sega/powervr2.cpp` | BSD-3-Clause (Angelo Salese, Olivier Galibert, David Haywood, MetalliC) |
| shading rules, modifier volumes, per-pixel order | `gfx/`, ported from WGSL and Zig | [Senryoku/Deecy](https://github.com/Senryoku/Deecy) `13f9a94`, `src/shaders`, `src/renderer.zig` | MIT; without the two places that come from GPL code (`aica.zig` `env_should_advance`, `sh4.zig` port A) |
| a sound driver translated word by word | `arm7/`, the method and parts | [DCRecomp/IllbleedRecomp](https://github.com/DCRecomp/IllbleedRecomp) `6df1c83`, `translator/sh4/src/recomp.cpp`, `system/aica/arm7*` | MIT |
| YUV converter, the parts of the stream that MAME leaves out | `gfx/`, adapted | [DCRecomp/BlueStingerRecomp](https://github.com/DCRecomp/BlueStingerRecomp) `13b7b8f`, `runtime/pvr`; [buhman/dreamcast](https://github.com/buhman/dreamcast) `c19821f`, `holly/ta_*_parameter.hpp` | MIT |
| register names, PPP, a sound driver with its source for tests | `system/`, `net/`, tests | [KallistiOS](https://github.com/KallistiOS/KallistiOS) `2c95990`, file by file | KOS licence (the text of BSD-3-Clause) |
| the Ethernet chip of the broadband adapter | `net/` | [qemu](https://github.com/qemu/qemu), `hw/net/rtl8139.c`: its header has to be read before | MIT, as flycast's copy says |

## Read, not copied

[flycast](https://github.com/flyinghead/flycast) `b515623` (GPL-2.0), [sp00nznet/dcrecomp](https://github.com/sp00nznet/dcrecomp) `3c60e6f` (GPL-2.0), [katana-recomp](https://github.com/CodaLilitari/katana-recomp) `ded8f8b`
(Apache-2.0 with an added condition), [dc-manatee](https://github.com/iamsh4/dc-manatee) `150e85c` (no licence).

## For the owner to look at

1. **The font in the boot ROM** is Sega's. A game that draws with it needs glyphs in the same layout: a font of NUE's choice, or none. Pending.
2. **Windows CE titles** (`0WINCEOS.BIN`) are another system: a kernel, DLLs, Direct3D. The loader recognises such a disc and says so. Pending whether they are wanted.
3. **An interpreter for sound drivers that nobody translated**: `arm7::Unknown::interpret`. The driver is a file of the game's disc, so a port can always translate it.
4. **V.42 for the modem** exists only in flycast (GPL); an own version is written from the ITU's recommendation.
5. **HeadHunterRecomp**'s native sound driver (MIT) was written from the disassembly of Sega's; not used.
6. **buhman/dreamcast** and other homebrew carry Sega's boot code (`sg_*`, `IP.BIN`): those files stay out.
7. Sega's hardware manuals circulate as scans and the open projects cite them. These modules use what those projects and the community wrote.
