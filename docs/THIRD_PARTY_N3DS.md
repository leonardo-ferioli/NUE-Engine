# Third-party code of the Nintendo 3DS modules (`src/legacy/n3ds`)

What the family shares is in [THIRD_PARTY_ARM.md](THIRD_PARTY_ARM.md). Commits are the ones that were read on 2026-12-26. A row moves to "In the tree" with the package that
brings the code, its notice and its folder.

## In the tree

Nothing yet: the interfaces are NUE's own.

## To be brought in by the packages that need it

| Component | For | Origin | Licence |
|---|---|---|---|
| Containers, kernel, services, CRO linker, DSP model, PICA200 (Rust, translated to C++) | every module | [fearkov/zakuro](https://github.com/fearkov/zakuro) `14e5786904727f8438600741e6b74b65be5e9f42` | MIT |
| Kernel, services, DSP, CSND, Y2R in C++ | system, audio | [zeranemesis/ctrnative](https://github.com/zeranemesis/ctrnative) `d6b0851c7017493b4139fcfd7fa0f98da4c9349e`, without its `sysdata/` (origin not stated) | MIT |
| PICA200 renderer in C++: registers, vertices, shader translation, textures, transfers | gfx | [zeranemesis/picanative](https://github.com/zeranemesis/picanative) `c6b31963f88fdfebd15327ce8db1508b70850202` | MIT |
| Structures of the containers | loader | [3DSGuy/Project_CTR](https://github.com/3DSGuy/Project_CTR) `d52c2b0e788c2d085763d7c5dcc4b2edd9ffb7d8` | MIT |
| Names and numbers: system calls, services, GPU registers, DSP structures | system, gfx, audio | [devkitPro/libctru](https://github.com/devkitPro/libctru) `b6a148795aa173d5708ddf8352bc6411c1671fad` | zlib, as its README says (there is no licence file) |
| Shader bytecode, float24, an assembler for tests | gfx | [neobrain/nihstro](https://github.com/neobrain/nihstro) `a969b1a6849b02679a1858847ba18bedd3a19d44` | BSD-3-Clause |
| How register values are built (tests) | gfx | [devkitPro/citro3d](https://github.com/devkitPro/citro3d) `9f21cf7b380ce6f9e01a0420f19f0763e5443ca7` | zlib |

## Studied and written anew

[azahar](https://github.com/azahar-emu/azahar) `303e667` (GPL-3.0), [Panda3DS](https://github.com/wheremyfoodat/Panda3DS) `0e9550e` (GPL-3.0),
[nathsou/3dsrecomp](https://github.com/nathsou/3dsrecomp) `1649de2` (EUPL-1.2), [fearkov/3dsrecomp](https://github.com/fearkov/3dsrecomp) `d143f2c` (no licence),
[3dstools](https://github.com/devkitPro/3dstools) `718d6f2` (no licence), [devkitarm-crtls](https://github.com/devkitPro/devkitarm-crtls) `1c0c102` (MPL-2.0). No file of them is copied.

## Questions for the owner

None of them stops the work.

1. **AAC**: some titles play music that the console's DSP decodes. No decoder under a permissive licence was found (symphonia MPL-2.0, FAAD2 GPL, FFmpeg LGPL, fdk-aac its own). **Pending**: the
   layer has a place for one (`AacDecoder`) and is silent without it.
2. **EUPL-1.2** is on neither of the owner's two lists; it was treated as copyleft.
3. **Shared font**: titles read the console's font at start. The layer makes one of its own; where the glyphs of Zakuro's come from was not checked, so they are not taken until it is.
4. **Encrypted titles** are refused: NUE has no keys.
