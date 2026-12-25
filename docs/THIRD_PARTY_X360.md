# Third-party code in the Xbox 360 module (`src/legacy/x360`)

**Where it comes from.** This module starts from [ReXenon](https://github.com/zer0ducksgiven/ReXenon) by zer0ducksgiven, commit
`c8f1b3e51be9e1f8719fceeda2ea66e0a66b05b6`, itself a fork of [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) by hedge-dev. Both are MIT.
The code is copied into this repository and is maintained here as part of NUE: it is not a submodule and does not follow upstream. The commit
"x360: import the Xbox 360 recompiler sources this module starts from" is the untouched copy, so `git diff <that commit> -- src/legacy/x360` is
everything NUE changed.

## Copied into the tree

Licence texts: `src/legacy/x360/licenses/`.

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| Recompiler, analyser, executable loader | `recomp/`, `analyse/`, `loader/` | ReXenon / XenonRecomp | MIT | no (tool) |
| `ppc_context.h`, copied into the generated code | `include/nue_legacy/x360/` | ReXenon / XenonRecomp | MIT | **yes** |
| XEX patching, kernel export tables | `loader/xex_patcher.*`, `loader/xbox/*.inc` | [Xenia](https://github.com/xenia-project/xenia), through XenonRecomp | BSD-3-Clause | no (tool) |
| PowerPC disassembler | `disasm/` | GNU binutils, through XenonRecomp | **GPL-2.0-or-later** (`ppc-dis.c`) | **no (tool)** |
| simde (the headers `ppc_context.h` needs) | `third_party/simde` | [simde](https://github.com/simd-everywhere/simde-no-tests) `a532a12` | MIT | **yes** |
| fmt (headers) | `third_party/fmt` | [fmt](https://github.com/fmtlib/fmt) `873670b` | MIT | no (tool) |
| toml++ (single header) | `third_party/tomlplusplus` | [tomlplusplus](https://github.com/marzer/tomlplusplus) `c4369ae` | MIT | no (tool) |
| xxHash | `third_party/xxhash` | [xxHash](https://github.com/Cyan4973/xxHash) `2bf8313` | BSD-2-Clause | no (tool) |
| LZX decoder | `third_party/lzx` | [libmspack](https://github.com/kyz/libmspack) `3059077` | LGPL-2.1 | no (tool) |
| AES | `third_party/aes` | [tiny-AES-c](https://github.com/kokke/tiny-AES-c) `2385675` | Unlicense | no (tool) |
| SHA-1 | `third_party/sha1` | TinySHA1, modified by Xenia | ISC-style (in the file) | no (tool) |

## What the GPL part means

The tools (`nue_x360_recomp`, `nue_x360_analyse`) contain `ppc-dis.c`, so **whoever distributes a build of those tools has to follow the GPL**: include its
text and offer the source. They run on the developer's machine only. `libnue`, the SDK package and the games do not contain or link that file:

- the tools are separate executables, off by default (`NUE_WITH_LEGACY_X360`) and not installed with the SDK;
- a game links `nue::legacy_x360`, which is headers only (MIT) and does not include anything of `disasm/`.

Keep it that way: do not include `disasm.h`, `dis-asm.h` or `ppc.h` from `include/`.

A game built from the generated code ships `ppc_context.h` and simde, so its notices must include `ReXenon-XenonRecomp-MIT.md` and `simde-MIT.txt`.

## Used from outside, not copied

Xenia Canary's XMA sources (`src/xenia/apu/xma_context*`, BSD-3-Clause) were read for the layout of the hardware contexts and the register addresses; `audio/xma_unit.cpp` contains
no code of theirs. The decoder it uses, `nue::audio`, contains number tables from FFmpeg: see [THIRD_PARTY_AUDIO.md](THIRD_PARTY_AUDIO.md).

Xenia's PowerPC instruction tests (`src/xenia/cpu/ppc/testing`): `tests/instructions/run.py` reads them from a Xenia checkout.
