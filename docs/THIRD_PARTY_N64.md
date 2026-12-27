# Third-party code in the Nintendo 64 modules (`src/legacy/n64`)

What the family shares (decoder, recompiler, sound voice, renderer, discs) is in [THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree: in a `third_party/` folder of the module that uses it, or rewritten in C++ with its notice at the top of the file.

| Component | For | Origin | Licence |
|---|---|---|---|
| the signal processor with its vector unit, the serial bus at the level of its frame, FlashRAM, the clock on the cartridge, controllers and accessories | `rsp`, `input`, `system` | [ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064`, `ares/n64/` | ISC, (c) 2004-2025 ares team, Near et al |
| RT64: the display list dialects, the RDP's state and texture memory, the hashes that name a microcode, combiner and blender | `gfx`; adapted to big-endian memory | [rt64/rt64](https://github.com/rt64/rt64) `d9817c68ffd7328cd0af383af124971489366e18`, `src/gbi`, `src/hle`, `src/shared` | MIT, (c) 2024 RT64 Contributors |
| libdragon: every bit of the RDP's modes, the reference decoder of the console's ADPCM, controller commands | `gfx`, `audio`, `input` | [DragonMinded/libdragon](https://github.com/DragonMinded/libdragon) `e356bf3f56f7afbf7e5246329562f145965cfdfc` | Unlicense |
| n64js: audio command lists | `audio`, if the interpreter is not enough; ported | [hulkholden/n64js](https://github.com/hulkholden/n64js) `1bb89195e00fdbe542a414a5caf132132913e01b` | MIT |
| RSPRecomp: microcode of the signal processor to C++ (the tool; the headers that its output needs are GPL-3.0 and are not used: `n64/rsp/vector.hpp` stands in their place) | `rsp_recomp` | [N64Recomp](https://github.com/N64Recomp/N64Recomp) `598ce2080004a5672d604dceadbda436045307b7`, `RSPRecomp/src/rsp_recomp.cpp` | MIT, (c) 2024 Wiseguy |
| the list of libultra's functions that a recompilation replaces | `bridge`, `system` | [N64Recomp](https://github.com/N64Recomp/N64Recomp) `598ce2080004a5672d604dceadbda436045307b7`, `src/symbol_lists.cpp` | MIT |
| instruction tests of processor and signal processor (values) | tests | [lemmy-64/n64-systemtest](https://github.com/lemmy-64/n64-systemtest) `196f5421173220eb2f63a7a99c64795dc0ea0698` (MIT), [PeterLemon/N64](https://github.com/PeterLemon/N64) `7085543e4a19d8c539fc9e0a4d2869e788b4ed4b` (Unlicense) | |

## Read, not copied

N64ModernRuntime `e4342ae0` and Zelda64Recomp `b65c482` (GPL-3.0), mupen64plus and its plugins, GLideN64 (GPL-2.0): behaviour and design. angrylion-rdp-plus `9c8b9ed` (no commercial use). ultralib `e24c836` and sm64 `9921382`:
Nintendo's SDK decompiled; structure layouts are written here again as facts, and none of their headers is used.

## For the owner to look at

1. **MAME's software RDP** (`src/mame/nintendo/n64_v.cpp` and its neighbours, `d9c2ae3`): BSD-3-Clause by the header of each file, inside a project distributed as GPL-2.0. It is the only exact one that is neither GPL nor non-commercial. Not
   brought; pending if an exact reference is wanted inside the tests.
2. **libultraship's Fast3D interpreter** says MIT; the same authors' own repository states a licence that forbids some binaries. RT64 covers the same ground and is what NUE uses.
3. **Hashes** of Nintendo's microcode (RT64's table) and of the five versions of the boot code: numbers computed from that code, not the code.
4. **Signatures to find libultra in a game without symbols** (shygoo/n64sym, MIT tool, data computed from the SDK's libraries): not brought. A project brings its symbols. Pending if the tool should find them.
5. **Pieces that exist only under the GPL**: microcodes of single studios (Factor 5, Rare, Boss) in graphics (GLideN64), MusyX, JPEG and HVQM tasks (mupen64plus-rsp-hle). Running the microcode on the signal processor needs none of them.
