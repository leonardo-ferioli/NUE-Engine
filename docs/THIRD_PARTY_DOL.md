# Third-party code in what GameCube and Wii share (`src/legacy/dol`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md): "decided" means that the licence was read and the piece is wanted, not that it is in the tree.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Vertex attributes, TEV and light rules, texture formats, copy formats of GX | decided | `gfx/third_party/aurora` | [Aurora](https://github.com/encounter/aurora) `f77492f`: `lib/gx/{command_processor,regs,shader,shader_info,attr_fmt}.cpp`, `lib/gfx/{texture_convert,tex_copy_conv,tex_palette_conv}.cpp` | MIT | **yes** |
| Memory card files | decided | `system/third_party/aurora` | the same, `lib/card/*` (`SRAM.hpp` keeps libogc's zlib notice too) | MIT, zlib | **yes** |
| Register models: serial, expansion, disc, video, audio, processor interface | decided, as the starting point | `system/`, `input/`, `audio/` | [pureikyubu](https://github.com/emu-russia/pureikyubu) `69572aa`: `src/{pi,vi,si,exi,di,ai,dsp,dspdma,memcard,cont}.cpp` | CC0-1.0 | **yes** |
| DOL, REL and linker map readers | decided (ported from Rust) | `loader/` | [decomp-toolkit](https://github.com/encounter/decomp-toolkit) `3eb7314`: `src/util/{dol,rel,rso,map}.rs` | MIT or Apache-2.0 | **yes** |
| Names and bits of registers | decided | the headers of each part | [libogc](https://github.com/devkitPro/libogc) `635e9e0`: `libogc/`, `gc/ogc/` only | zlib-style | **yes** |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| Dolphin `fdecfb0` | GPL-2.0-or-later | behaviour of every part; its FIFO logs (`.dff`) as a trace format |
| wiiparty-recomp `7830529` | GPL-3.0-or-later | a recompiled game that keeps its own operating system: contexts on fibers, interrupts at loops |
| GXRuntime `8a47b0e`, GekkoAOT `e21bbb5` | GPL-3.0 | devices and graphics for recompiled GameCube code |
| dolsdk2004 `2328b41`, ogws `e56d61f` | none, CC0: decompilations of the consoles' SDK | what the code inside every game does and how its structures lie. Never copied, whatever their files say |
| hwtests `f28077b` | GPL-2.0 | results measured on a console |

## Only found where it cannot be copied from: written again

| Piece | Found in |
|---|---|
| Model of the AX microcodes (GameCube and Wii) | Dolphin, GXRuntime (GPL) |
| Model of the JAudio ("Zelda") microcodes | Dolphin (GPL) |
| User-mode network behind the Broadband Adapter | Dolphin (GPL); pureikyubu has a small one (CC0) |

## For the owner

- **CC0-1.0** is not in the list of licences of the order; treated as one that may be brought in. `src/bootrtc.cpp` of pureikyubu carries another author's copyright line:
  left out.
- **Aurora's headers** (`include/dolphin/**`) are MIT but repeat the names, enumerations and structures of the console's SDK. Only `lib/` is used.
- **Firmware**: the fonts in the boot ROM, the DSP's instruction and coefficient ROMs and the AX microcode are the console's. NUE has none of them: a font file of its
  own in that format is needed for games that show text with the system's font, and the resampler of the AX model uses coefficients of our own.
