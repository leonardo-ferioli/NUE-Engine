# Third-party code of the Switch modules (`src/legacy/switch`)

What the family shares is in [THIRD_PARTY_ARM.md](THIRD_PARTY_ARM.md). Commits are the ones that were read on 2026-12-26. A row moves to "In the tree" with the package that
brings the code, its notice and its folder.

## In the tree

Nothing yet: the interfaces are NUE's own.

## To be brought in by the packages that need it

| Component | For | Origin | Licence |
|---|---|---|---|
| Kernel, loader, start of a title, messages; `nn::` functions; audio renderer, effects; NVN front end; layout of textures; the list of 60 behaviours of the GPU (`docs/maxwell.md`) | bridge, system, audio, gfx | [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd03e489b5e09f150e7b684aa77ed0342a3e`; its `THIRD_PARTY_NOTICES.md` names where each file came from, and those rows come along | MIT |
| Services one by one, input ring, guests for tests, shader opcode table `mxisa.json` | system, input, maxwell, tests | [Ludwiing/nxrecomp](https://github.com/Ludwiing/nxrecomp) `ea54db8b439d58d827cd324ee60fb119d2ebed78` | MIT; `mxisa.json` was made from Ryujinx's tables (MIT): both notices |
| Maxwell translator in C, the image of a RomFS, services | maxwell, system | [peiikai/LASRecomp](https://github.com/peiikai/LASRecomp) `f637469b2d36ad392f7299983702b102fd54ba86` | MIT |
| The widest set of `nn::` functions and NVN names | system, input, gfx | [seedds/nxnative](https://github.com/seedds/nxnative) `67b5e6d21c2100f9362bf4fde9692e05b6276059` | MIT |
| NVN front end and Vulkan back end in small files | gfx | [adriadam10/mkw-recomp](https://github.com/adriadam10/mkw-recomp) `c0923754193632fb51a7bebc106b390f38069c22` | MIT |
| Texture layout, descriptors | gfx | [devkitPro/deko3d](https://github.com/devkitPro/deko3d) `373bfd43d8b2d805fa2eb7d406dbb823032df958` | zlib |
| Names and numbers of system calls, messages, services | bridge, system | [switchbrew/libnx](https://github.com/switchbrew/libnx) `846b36ed45ee65afaafc683edc77cb115b58c689` | ISC |
| Writers of NSO, NRO, NPDM, RomFS (for tests) | loader | [switchbrew/switch-tools](https://github.com/switchbrew/switch-tools) `22756068dd0ed6ff9734c59cb4f99ebd3f62555b` | ISC |
| Class and shader header of the GPU | maxwell, gfx | [NVIDIA/open-gpu-doc](https://github.com/NVIDIA/open-gpu-doc) `9fdf5c4062007929d9f4e6cbad9c9771fe61b880` | MIT |
| Behaviour of the audio renderer by revision | audio | Ryujinx.Audio, through [KKiiya/Ryujinx-OpenPak](https://github.com/KKiiya/Ryujinx-OpenPak) `a7761955537f51d21a34aecdcbaf47de754e6e9a` | MIT text; see question 2 |
| The decoder class `movie::Decoder` of the SDK: its functions, its queues, its events | movie | totk-pc-recomp `runtime/ov_movie.c`, nxnative `dm/host/hle_movie.c`, LASRecomp `runtime/hle/movie.c`, at the commits above | MIT. The libraries they call (libvpx, FFmpeg) do not come along |
| LZ4 block decoder | loader | NUE's own: the format is a page long | |

## Studied and written anew

[Atmosphere](https://github.com/Atmosphere-NX/Atmosphere) `5a18bc2` (GPL-2.0): how the kernel behaves; structures of NSO, MOD0, NPDM. [To-Recomp/nxrecomp](https://github.com/To-Recomp/nxrecomp)
`5eef506`, [smo-recomp](https://github.com/Coz-0/smo-recomp) `0414341`, [ScarletNX](https://github.com/scarletnx/ScarletNX) `e1ceb81` (GPL-3.0),
[SwitchRECOMP](https://github.com/SwitchRECOMP-Dev/SwitchRECOMP) `713c861` (AGPL-3.0): design. No file of them is copied.

## Questions for the owner

None of them stops the work.

1. **`nvn.h`**, the header with NVN's types that most of these projects use, is MIT by its own notice ("h1k421, reconstructed from Darksiders II DWARF information"): the names, values and
   sizes come from the debug information of a commercial program that was built with the console's SDK. NUE writes a header of its own with what the layer uses; bringing the file as it is
   would save work.
2. **Ryujinx**: the text is MIT, but the project's own repository is gone from GitHub and a mirror was taken down in 2025. What came through the three MIT projects above names both origins.
3. **Fonts**: the console's six are firmware and are not here. The layer draws the button symbols itself and takes font files from the port's configuration; Noto Sans (SIL OFL 1.1) would be a
   default, not in the tree.
4. **Video**: titles' films need VP9 and H.264 decoders, which NUE does not have. libvpx is BSD-3-Clause and could be brought in; it is large. Until then the pictures are black, and a port
   can plug in a decoder.
5. Reading NSP or XCI files needs keys of a console: not done. The input is the two folders that the owner of a title dumps, `exefs/` and `romfs/`.
