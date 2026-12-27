# Third-party code in the MIPS family module and the modules it shares

`src/legacy/mips`, `src/legacy/raster`, `src/legacy/spu`, `src/legacy/disc`, `src/legacy/host_sound`, `src/legacy/host_sockets`. The consoles have registers of their own: [PlayStation](THIRD_PARTY_PS1.md), [PlayStation 2](THIRD_PARTY_PS2.md),
[PSP](THIRD_PARTY_PSP.md), [Nintendo 64](THIRD_PARTY_N64.md).

## In the tree

Licence texts: `src/legacy/mips/licenses/`, and beside the code.

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| rabbitizer: decoder for the five processors | `src/legacy/mips/third_party/rabbitizer` (`include/`, `src/`, `tables/tables/`, unchanged) | [Decompollaborate/rabbitizer](https://github.com/Decompollaborate/rabbitizer) `724a49a5b4dbfb99f1a9e6992e63964fd29c90c8` (branch `1.x`) | MIT | no (tool) |
| toml++ (single header) | `src/legacy/mips/third_party/tomlplusplus` | [tomlplusplus](https://github.com/marzer/tomlplusplus) `c4369ae`, the copy of `src/legacy/x360` | MIT | no (tool); the Nintendo 64 loader reads a project's symbols with it |

The switch between strands (`src/legacy/mips/runtime/strand.cpp`) is NUE's own, from `src/legacy/xone/kernel/fiber_switch.cpp`.

The headers of `host_sound` and `host_sockets` are NUE's own, from the branch of the PowerPC consoles (`23aa015`). Compressed formats (cso, PRX, `sceDeflt`) use the audio module's copy of zlib
([THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md)) through the target `nue_legacy_inflate`.

**No GPL or LGPL code**, in the tools either.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree.

| Component | For | Origin | Licence |
|---|---|---|---|
| instruction semantics, jump table analysis, the shape of the emitter | `emit/`, `analyse/` | [N64Recomp/N64Recomp](https://github.com/N64Recomp/N64Recomp) `598ce2080004a5672d604dceadbda436045307b7` | MIT, (c) 2024 Wiseguy |
| Allegrex and VFPU translation and helpers | `emit/allegrex.cpp`, `emit/vfpu.cpp`, `ops/` | [sp00nznet/psprecomp](https://github.com/sp00nznet/psprecomp) `14749c1f9a94cecf55070d676ce80bc61cf49a5f`, without `tools/allegrexrecomp/crypto` and `keys.*`; [TeamGDB/PortableKit](https://github.com/TeamGDB/PortableKit) `33800c4060c53f3233e08f8ab2cc4590a0872063`, `include/psprecomp/allegrex_context.hpp` | MIT |
| VFPU register numbering and encodings | the same | [kotcrab/ghidra-allegrex](https://github.com/kotcrab/ghidra-allegrex) `4e46aa146a6e8fc3369cf4a7e4053f3ea5b05a1d` | Apache-2.0 |
| exact floating point of the VR4300, load delay of the R3000A | `ops/`, `interp/` | [ares-emulator/ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064`, `ares/n64/cpu`, `ares/ps1/cpu` | ISC |
| R5900 MMI, truncating float add and multiply | `ops/` | [jpd002/Play-](https://github.com/jpd002/Play-) `fcca0c4ad8dc6cbc4f182194a067247a9c564f7c`, `Source/ee` | BSD-2-Clause; `FpAddTruncate.cpp` and `FpMulTruncate.cpp` also LLVM's (compiler-rt) |

## Read, not copied

| What | Why not |
|---|---|
| [ran-j/PS2Recomp](https://github.com/ran-j/PS2Recomp) `d21b8ac6`, [N64Recomp/N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime) `e4342ae0`, [wizardengineer/psprecomp](https://github.com/wizardengineer/psprecomp) `d38e10b9`, [Jstar269/Nakagawa-Recomp](https://github.com/Jstar269/Nakagawa-Recomp) `c77775d5`, PCSX2 `a8609264`, PPSSPP `29f0a23d`, [pspdev/vfpu-docs](https://github.com/pspdev/vfpu-docs) `f283bbb8` | GPL: behaviour and design only; what NUE needs of them is written again |
| [RetroPortingToolKit/psxrecomp](https://github.com/RetroPortingToolKit/psxrecomp) `b0da6ff6` | PolyForm Noncommercial: nothing of it can enter a project with a commercial licence |
| [decompals/ido-static-recomp](https://github.com/decompals/ido-static-recomp) `e413af17`, [Dillonb/n64-tests](https://github.com/Dillonb/n64-tests) `bffe242e` | no licence |

Test suites that a script or CI reads from a checkout, never copied here: [ps2autotests](https://github.com/unknownbrackets/ps2autotests) `97469ffb` (ISC; its programs contain ps2sdk, AFL-2.0),
[pspautotests](https://github.com/hrydgard/pspautotests) `59f23c04` (no licence), [SingleStepTests/r3000](https://github.com/SingleStepTests/r3000) `51e22744` (MIT).

## For the owner to look at

1. **Play!'s `FpAddTruncate.cpp` and `FpMulTruncate.cpp`** derive from LLVM's compiler-rt. Both notices go with them if they are brought.
2. **Bit-exact VFPU mathematics.** The tables behind the PSP's `vsin`, `vcos`, `vrsq`, `vrcp` and the rest exist only in PPSSPP (GPL-2.0-or-later) and Nakagawa-Recomp (GPL-3.0-or-later). NUE uses the host's mathematics, which
   differs in the last bits. Pending: whether an own derivation from measurements is wanted.
3. **An interpreter for code that was not known at build time.** The order asks for a static recompiler. The family has an interpreter as the reference of its tests; whether a game may fall back on it by default is
   the owner's decision.
4. **pspautotests has no licence** (its file is a placeholder). It is the only record of what a real PSP answers. Read from a checkout only.
