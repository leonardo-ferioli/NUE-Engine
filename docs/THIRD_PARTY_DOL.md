# Third-party code in what GameCube and Wii share (`src/legacy/dol`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md): "decided" means that the licence was read and the piece is wanted, not that it is in the tree.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Vertex attributes, TEV and light rules, texture formats, copy formats of GX | decided | `gfx/third_party/aurora` | [Aurora](https://github.com/encounter/aurora) `f77492f`: `lib/gx/{command_processor,regs,shader,shader_info,attr_fmt}.cpp`, `lib/gfx/{texture_convert,tex_copy_conv,tex_palette_conv}.cpp` | MIT | **yes** |
| Memory card files | decided | `system/third_party/aurora` | the same, `lib/card/*` (`SRAM.hpp` keeps libogc's zlib notice too) | MIT, zlib | **yes** |
| Register models: serial, expansion, disc, video, processor interface | decided, as the starting point | `system/`, `input/` | [pureikyubu](https://github.com/emu-russia/pureikyubu) `69572aa`: `src/{pi,vi,si,exi,di,memcard,cont}.cpp` | CC0-1.0 | **yes** |
| DOL, REL and linker map readers | yes, written anew in C++ after it (the notice is `LICENSE-decomp-toolkit.md`) | `loader/executable/`, `loader/names/` | [decomp-toolkit](https://github.com/encounter/decomp-toolkit) `3eb7314`: `src/util/{dol,rel,map,config}.rs` | MIT or Apache-2.0 (MIT taken) | **yes** |
| Answer to the boot ROM of a Game Boy Advance: the word with the length, the logo and the mask | yes, altered (the logo is an argument, a short program counts as 0x200 bytes, the word has the console's order) | `audio/common/third_party/fix94/joyboot_key.hpp` | [gba-link-cable-rom-sender](https://github.com/FIX94/gba-link-cable-rom-sender) `615f39a`: `calckey()` of `source/main.c` | MIT (`LICENSE` there) | **yes** |
| Names and bits of registers | decided | the headers of each part | [libogc](https://github.com/devkitPro/libogc) `635e9e0`: `libogc/`, `gc/ogc/` only | zlib-style | **yes** |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| Dolphin `fdecfb0` | GPL-2.0-or-later | behaviour of every part; its FIFO logs (`.dff`) as a trace format |
| wiiparty-recomp `7830529` | GPL-3.0-or-later | a recompiled game that keeps its own operating system: contexts on fibers, interrupts at loops |
| GXRuntime `8a47b0e`, GekkoAOT `e21bbb5` | GPL-3.0 | devices and graphics for recompiled GameCube code |
| dolsdk2004 `2328b41`, ogws `e56d61f` | none, CC0: decompilations of the consoles' SDK | what the code inside every game does and how its structures lie. Never copied, whatever their files say |
| pureikyubu `69572aa` (`src/{ai,dspai,dspdma,dsp,dsparam}.cpp`) | CC0-1.0 | the sound's registers: meant as the starting point of `audio/`, but it plays by the host's time, runs the DSP's own instructions and has no expansion behind the ARAM, so nothing of it came in |
| Dolphin `fdecfb0` (`HW/{AudioInterface,DSP}.cpp`, `HW/DSPHLE/`) | GPL-2.0-or-later | for `audio/`: measured times (246 cycles for 32 bytes of ARAM, 130 ticks for the DSP's stub, the late first interrupt of the audio DMA), the mails of the DSP's ROM, and the numbers under which its lists have the programs for the memory card and the Game Boy Advance |
| libogc `635e9e0` (`libogc/{aram,dsp,card,system,audio}.c`) | zlib-style | the order in which a library uses the sound's registers. The DSP programs in it (the start's stub, the card's unlock) were read, and numbered to be recognised; they are not in the tree |
| dolsdk2004 `2328b41` (`src/os/OSLink.c`, `src/dvd/dvdfs.c`) | none | for `loader/`: what each type of relocation writes and which places advance, that only a module's first list counts, and how a path is searched in the table of files |
| Dolphin `fdecfb0` (`Core/Boot/DolReader.cpp`, `DiscIO/{FileSystemGCWii,DiscUtils,Blob}.cpp`) | GPL-2.0-or-later | for `loader/`: what makes a table of files damaged, the sizes of the discs, the first bytes of compressed images |
| DolRecomp `02e27ac` (`tests/fixtures`) | GPL-3.0 | for `loader/`: what the maps look like that its users have. The maps of the tests are typed anew |
| dolsdk2004 `2328b41` (`src/os/{OSInterrupt,OSContext,OSAlarm,OS}.c`), ogws `e56d61f` (`src/revolution/OS/OSInterrupt.c`) | none, CC0 | for `bridge/`: the numbers of the interrupts, the order in which they are served, the places of the tables, the masks and the current context in low memory, the layout of OSContext, that the decrementer's handler does not return |
| Dolphin `fdecfb0` (`Core/PowerPC/Interpreter/Interpreter_SystemRegisters.cpp`, `Core/PowerPC/MMU.cpp`, `Core/HW/GPFifo.cpp`, `Core/Boot/Boot_BS2Emu.cpp`) | GPL-2.0-or-later | for `bridge/`: which special registers have effects, the DMA of the locked cache, what fills the pipe, the values that registers have at a program's start |
| wiiparty-recomp `7830529` (`interrupts.cpp`, `threads.cpp`) | GPL-3.0-or-later | for `bridge/`: that serving interrupts at backward branches is enough for a whole game |
| GBATEK | document | the colours and speeds of the Game Boy Advance's logo during a transfer |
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
- **The Game Boy Advance's answer** has two constants of the console's own cipher in it (eight letters of a name). They are what the boot ROM compares with, and stand in FIX94's
  source under MIT.
- **Firmware**: the fonts in the boot ROM, the DSP's instruction and coefficient ROMs and the AX microcode are the console's. NUE has none of them: a font file of its
  own in that format is needed for games that show text with the system's font, and the resampler of the AX model uses coefficients of our own.
