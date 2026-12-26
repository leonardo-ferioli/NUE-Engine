# Third-party code in the PlayStation 4 modules (`src/legacy/ps4`)

The modules are written from public descriptions of the console and from reading other projects. No console firmware, no SDK file, no key of a game is in the tree, and nothing here
decrypts anything: a project gives the loader files that are already decrypted.

## Copied into the tree

Each package that brings code adds its row, with the licence text next to the code.

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| (planned) ATRAC9 decoder | `audio/third_party/libatrac9` | [Thealexbarney/LibAtrac9](https://github.com/Thealexbarney/LibAtrac9) `efca2e3af35562a09a9bb6deed90e45b4b824dc4`, `C/src` | MIT | **yes** |
| (planned) register numbers and fields of the GPU, a list made from | `gfx/pm4/registers.hpp` | [GPUOpen-Drivers/pal](https://github.com/GPUOpen-Drivers/pal) `2de164b431f8a27652e63513ae73338dc512e5bf`, `src/core/hw/gfxip/gfx6/chip/` | MIT | **yes** |

## Read, and written again

| Project | Commit read | Licence | Case |
|---|---|---|---|
| [shadPS4](https://github.com/shadps4-emu/shadPS4) | `e1fd963a7da6361ef5e4c51b20283dc28777360b` | **GPL-2.0-or-later** | the most complete reference: structures, names, numbers. Facts only, the code is NUE's own |
| [PS4Recomp](https://github.com/wie-project/PS4Recomp) | `d0f891f49a6ecacb540510b0ad6209d707784a95` | **GPL-2.0** | as above |
| [OpenOrbis toolchain](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain) | `0a1aaf9dd4a92695538bdeb09fb056d06dd11725` | **GPL-3.0** | its documents on the ELF format; names and signatures of functions. No header copied |
| [RPCSX](https://github.com/RPCSX/rpcsx) | `e8ae1481ab7ba04d5c6bef89dd852aabba2c88ff` | **GPL-2.0** | numbers of system calls |
| [Kyty](https://github.com/InoriRus/Kyty) | `4733b7e1c91b10554a52007903d74dc76c39a230` | MIT | may be brought: command processor, shader decoder, `va_list` |
| [GPCS4](https://github.com/Inori/GPCS4), [fpPS4](https://github.com/red-prig/fpPS4) | `88480de3`, `04cefd43` | **GPL-3.0**, **LGPL-2.1** | folders looked at only |
| AMD, "Southern Islands Series Instruction Set Architecture" and "Sea Islands Series ..." | documents | - | the shader code |

## Doubts and decisions for the owner

1. **The 16-byte constant of the import names** (`include/nue_legacy/ps4/bridge/nid.hpp`). The console names its functions by a hash of the name and these bytes. Every public tool prints
   them; they are the same for all programs and decrypt nothing. Without them no import can be bound. NUE has it: say if it must go.
2. **Names behind the hashes.** The lists that exist (idc/ps4libdoc `8bff4863`, those inside shadPS4 and PS4Recomp) have no licence of their own. NUE needs none, because it hashes the
   names of what it implements; a list would only put a name in the message about a function that is missing. Not brought. `set_nid_names` lets a project give its own.
3. **AAC** (`libSceAjm`, movies). FFmpeg's decoder is LGPL; Fraunhofer's has a licence of its own that is none of the usual ones. PacketVideo's, in Android up to 4.0, is Apache-2.0:
   package `ps4-audio-codecs` looks at it, and if it does not hold, AAC stays pending here.
4. **Video** (`libSceAvPlayer`, `libSceVideodec`: H.264, HEVC). Nothing in NUE decodes it, and the projects read use FFmpeg or the system's decoder. Pending.
5. **The driver's default GPU state** (`sceGnmDrawInitDefaultHardwareState*`). The exact words the console writes are in shadPS4's GPL file `gnmdriver_init.h`. NUE writes a packet of its
   own and takes the defaults from AMD's public documents; which other default a title needs is found by running it.
6. **Kyty's tables for tiled textures** (`src/Graphics/Tables/TileTextureInfo_*.inc`): MIT as the repository, but where the numbers come from is not said. Not used: the tiling of
   `src/legacy/d3d11x` computes them.
