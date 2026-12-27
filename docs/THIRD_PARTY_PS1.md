# Third-party code in the PlayStation modules (`src/legacy/ps1`)

What the family shares (decoder, recompiler, sound voice, renderer, discs) is in [THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree: in a `third_party/` folder of the module that uses it, or rewritten in C++ with its notice at the top of the file.

| Component | For | Origin | Licence |
|---|---|---|---|
| OpenBIOS: the kernel's functions, tables, events, exceptions, `cdrom:` and `bu:` devices, the patches that games apply | `system/kernel`, ported from C to host code | [pcsx-redux/nugget](https://github.com/pcsx-redux/nugget) `2b06a86e4fb5f2ef3b55effd44c76827576ab759`, `openbios/`, `common/` | MIT, PCSX-Redux authors |
| RecompOne: kernel calls, GTE, sound chip, ADPCM of the disc, film decoder, serial line, memory card, disc drive | wherever its C# is the clearest source; ported | [BlackLabelHQ/RecompOne](https://github.com/BlackLabelHQ/RecompOne) `23ba391b3535eb8f0890640d411e3217384e3475`, `RecompOne.Runtime/` | MIT, (c) 2026 flaffy |
| the geometry engine | `gte` | [ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064`, `ares/ps1/cpu/interpreter-gte.cpp` | ISC |
| test vectors of the geometry engine, measured on a console; pictures and logs | `tests/legacy/ps1/gte` (a part of them), the rest read from a checkout | [JaCzekanski/ps1-tests](https://github.com/JaCzekanski/ps1-tests) `f727802fead11f1daa7549285548392ef87749cb` | MIT, (c) 2020 Jakub Czekanski |
| register names and small programs to assemble by hand | tests | [spicyjpeg/ps1-bare-metal](https://github.com/spicyjpeg/ps1-bare-metal) `8acb8d09e98b216e9a2e8d78d390f5c2da16b9a9` | MIT |

## Read, not copied

PCSX-Redux's emulator `4ec94dc1` and Beetle PSX `6aab1a0e` (GPL-2.0), PSn00bSDK `5d9aa2d3` (MPL-2.0), DuckStation `ff2ab331` (CC BY-NC-ND and PolyForm Strict), psxrecomp `b0da6ff6` (PolyForm Noncommercial), psx_psyq_signatures
`e9e46e7e` (no licence).

## For the owner to look at

1. **psx-spx**, the hardware documentation that every open project uses ([psx-spx](https://github.com/psx-spx/psx-spx.github.io) `6d7d1bc1`), states no licence and says of itself that it is not clean-room. NUE takes facts from it
   (addresses, numbers, behaviour), and none of its text or tables.
2. **The Gaussian table of the sound chip** (512 numbers in `src/legacy/spu`): read out of the chip; every implementation has the same numbers.
3. **Signatures of Sony's library functions** (RecompOne `signatures/psyq.json`, psx_psyq_signatures) come from Sony's object files. Not brought and not needed: the layer works at the level of the hardware. Pending if naming library functions is
   wanted.
4. **Fonts for the kernel's character functions**: OpenBIOS's come from a public-domain Japanese font with an attribution text.
5. **Overlays captured at run time** exist only in psxrecomp. Here a project names its overlays at build time.
