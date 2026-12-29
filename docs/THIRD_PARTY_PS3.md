# Third-party code in the PlayStation 3 modules (`src/legacy/ps3`)

The conventions are those of [THIRD_PARTY_PPC.md](THIRD_PARTY_PPC.md): "decided" means that the licence was read and the piece is wanted, not that it is in the tree.

## Brought in

| Component | In the tree | Where | Origin | Licence | In a game? |
|---|---|---|---|---|---|
| Structures and numbers of system calls, pads, sound ports, GCM commands | decided | the headers of each part | [PSL1GHT](https://github.com/ps3dev/PSL1GHT) `d9a6032`: `ppu/include/`, `spu/libsputhread/` (not `tools/geohot`: it has keys) | MIT | **yes** |
| Bits of the RSX's 3D class | decided | `gfx/` | [envytools](https://github.com/envytools/envytools) `f102b82`: `rnndb/graph/nv30-40_3d.xml` | MIT | **yes** |
| Encoding of vertex and fragment programs | no code: the decoders are written here, the numbers of bits and operations were read | `gfx/shaders/isa/` | [Mesa](https://gitlab.freedesktop.org/mesa/mesa) `436a827`: `src/gallium/drivers/nouveau/nv30/nvfx_shader.h`, `nv40_vertprog.h`; [PSL1GHT](https://github.com/ps3dev/PSL1GHT) `d9a6032`: `common/librsxcgc/common/` | MIT (Mesa's two files have no notice of their own); MIT, Apache-2.0 | no |
| zlib (inflate, for debug SELF files) | used where it is | `src/audio/third_party/zlib` | see [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md) | zlib | **yes** |
| stb_image, stb_truetype (`cellPngDec`, `cellJpgDec`, `cellGifDec`, `cellFont`) | the first used where it is; the second decided | `src/texture/third_party/stb`; `system/sysutil/third_party/stb` | [stb](https://github.com/nothings/stb) | MIT or public domain | **yes** |
| Structures and constants of the film libraries | decided | `system/media/` | [ps3recomp](https://github.com/sp00nznet/ps3recomp) `e85647a`: `libs/codec/{cellPamf,cellDmux,cellVdec,cellVpost,cellSail}.{c,h}`; not its FFmpeg files | MIT | **yes** |
| Command words, textures, tiled regions of the RSX; formats of SPURS jobs | decided, piece by piece | `gfx/third_party/ps3recomp`, `spurs/third_party/ps3recomp` | [ps3recomp](https://github.com/sp00nznet/ps3recomp) `e85647a`: `libs/video/{rsx_commands.h,rsx_texture_layout.c,rsx_tiling.c,rsx_vertex_fetch.c}`, `runtime/spu/spurs_job.c` | MIT | **yes** |

## Read, not copied

| Project | Licence | What for |
|---|---|---|
| RPCS3 `127867b` | GPL-2.0 | the reference for behaviour: kernel, libraries, RSX, SPURS |
| ps3autotests `b5cff06` | GPL-2.0 | programs with what a real console printed; read from a checkout |

## Only found where it cannot be copied from: written again

| Piece | Found in |
|---|---|
| ATRAC3plus and ATRAC3 decoders (`src/legacy/atrac`, [THIRD_PARTY_ATRAC.md](THIRD_PARTY_ATRAC.md)) | FFmpeg and copies of it (LGPL-2.1) |
| The behaviour of SPURS in source form | RPCS3 (GPL-2.0, and it is partial) |
| Decoders of H.264, MPEG-2 and DivX video (`cellVdec`) | not written: `src/legacy/host_video` is the place for a port's own; pictures are black without one |

## For the owner

- **ps3recomp** is MIT. Its `rsx_fp_decompiler.c` says that it follows named functions of RPCS3's (GPL) fragment decompiler, and other files mention RPCS3. Its shader
  translators are therefore not brought in: ours are written from the encoding.
- **RPCS3 was read for the RSX's shaders** (GPL-2.0, `127867b`: `rpcs3/Emu/RSX/Program/`, both decompilers and the GLSL snippets among it, `VK/VK{Vertex,Fragment}Program.cpp`, `gcm_enums.h`).
  `gfx/shaders/` has no line of it: it writes SPIR-V from its own structure, where RPCS3 writes GLSL text. But what the encodings and Mesa do not say was learnt there or compared
  with it: values of registers (fog, alpha test, coordinates, sRGB), the attribute formats, the remap word, dropped texels, depths read as bytes, how branches and the overlapping halves
  behave. Whoever wrote it had RPCS3's code before them, so it is not a clean-room work; whether that is enough is the owner's word.
- **The name hash.** Import names are SHA-1 over the name and a fixed suffix of 16 bytes that belongs to the console's linker. It is in every open tool and is no key;
  the layer carries it, to compute the numbers of its own functions.
- **SPURS and the codecs are firmware** (`libsre`, `libatrac3plus`...). NUE writes its own. A port may recompile the module from its owner's console instead: the loader
  takes it like any module of the game, and nothing of it enters the repository. Whether NUE should support that in its documentation is the owner's word.
- **Structures of SPURS** are described by ps3recomp as quoted from the SDK's headers. Names and offsets of a binary interface, no code.
- **Keys**: retail SELF, `.edat` and `.sdat` files are encrypted. The loader takes decrypted ELF files and debug SELF files, and holds no key.
- **System fonts** (`/dev_flash/data/font`) are firmware: a game that uses `cellFont` needs a substitute.
