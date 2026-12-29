# Third-party code in the Wii U modules (`src/legacy/wiiu`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md): "decided" means that the licence was read and the piece is wanted, not that it is in the tree.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| AMD's address library, R600 | decided | `gfx/third_party/addrlib` | [decaf-emu/addrlib](https://github.com/decaf-emu/addrlib) `194162c` | MIT (AMD) | **yes** |
| Opcodes of the graphics processor | **yes** | `gfx/shaders/third_party/mesa/r700_alu.inc` (licence beside it) | [Mesa](https://gitlab.freedesktop.org/mesa/mesa) `436a827`: the table `r600_alu_op_table` of `src/gallium/drivers/r600/r600_isa.c`, the columns of the R700, written out as a list of macros | MIT, Copyright 2012 Vadim Girlin | **yes** |
| Writer of fetch shaders | **yes**, adapted | `gfx/shaders/fetch/make.cpp` (licence in `gfx/shaders/third_party/tekken`) | [Tekken Tag Tournament 2 port](https://github.com/Petexy/Tekken-Tag-2-Recompiled) `19ace6c`: `runtime/src/gx2/shader.cpp` | MIT, Copyright 2026 Petexy / Linexy | **yes** |
| RPX reader, EABI rules, packet writer, microcode decoder, heaps | decided, as the starting point | the folder of each part, `third_party/tekken-recomp` where a file is taken as it is | [Tekken Tag Tournament 2 port](https://github.com/Petexy/Tekken-Tag-2-Recompiled) `19ace6c`: `recomp/src/{rpx,program}.cpp`, `runtime/src/{os,gx2,gpu,latte}/` | MIT | **yes** |
| Structures, enumerations and export lists of the system libraries | decided | the headers of each part | [wut](https://github.com/devkitPro/wut) `e278713`: `include/`, `cafe/*.def` | zlib | **yes** |
| zlib (inflate) | used where it is | `src/audio/third_party/zlib` | see [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md) | zlib | **yes** |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| decaf-emu `e6c528a` | GPL-3.0 | loader, kernel and libraries close to the originals; results recorded on a console |
| Cemu `c9f3f1b` | MPL-2.0 | what games need; the graphics processor |
| ZeldaWWHDRecomp `0ba6a4b` | MPL-2.0 | threads that hold one of three cores |
| wut-tools `b22de1a` | GPL-2.0 | the numbers of the RPX format |

## For the owner

- **Smash4PC** (`f145e7f`, MIT) is published by another account than the copyright holder its licence names, and vendors MPL code. Where both have a file it is taken
  from the Tekken port; nothing else of it is used.
- **nWiiURecomp** (`d911856`): the README says GPL-3.0, the licence file holds "404: Not Found". Not used.
- **H.264** (`h264.rpl`): NUE has no video decoder, and every one there is brings a licence or patent question. The library answers through
  `src/legacy/host_video`: a port may plug in a decoder, and pictures are black without one.
