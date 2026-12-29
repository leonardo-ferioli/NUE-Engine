# Third-party code in the x86-64 family module (`src/legacy/x64`)

The recompiler is NUE's own. What is not is listed here, with the commit it comes from. "In a game?" says whether a program built from recompiled code carries it: then its
notice goes into the game's notices.

## Copied into the tree

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| Zydis v4.1.1 (decoder, encoder, formatter) | `third_party/zydis` (`include/`, `src/`, `LICENSE`), untouched | [zyantific/zydis](https://github.com/zyantific/zydis) `a2278f1d254e492f6a6b39f6cb5d1f5d515659dc` | MIT | no (tool and tests) |
| Zycore v1.5.2 (what Zydis needs) | `third_party/zycore` (`include/`, `src/`, `LICENSE`), untouched | [zyantific/zycore-c](https://github.com/zyantific/zycore-c) `0b2432ced0884fd152b471d97ecf0258ff4d859f` | MIT | no (tool and tests) |
| Berkeley SoftFloat 3e, its 80-bit half: the arithmetic of the x87 unit | `third_party/softfloat` (`source/`, `COPYING.txt`), untouched; `nue/` and `sources.cmake` are ours | [ucb-bar/berkeley-softfloat-3](https://github.com/ucb-bar/berkeley-softfloat-3) `5c06db33fc1e2130f67c045327b0ec949032df1d` | BSD-3-Clause | **yes** |

## Used from another module of NUE

| Component | Where it is | Licence | In a game? |
|---|---|---|---|
| simde: the vector instructions on processors that are not x86 | `src/legacy/x360/third_party/simde` (origin in [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md)) | MIT | **yes** |
| toml++: the configuration file | `src/legacy/x360/third_party/tomlplusplus` | MIT | no (tool) |

[REQUESTS_X64.md](REQUESTS_X64.md) asks for a common place for both.

## Read, and written again

Nothing of these is in the tree. A package that brings a piece of an MIT one adds its row above.

| Project | Commit read | Licence | What was taken from it |
|---|---|---|---|
| [Awis13/x86recomp](https://github.com/Awis13/x86recomp) | `1c90fe3a5dad37d0cca551fc9c8ab66a106ede1e` | MIT | the idea of testing each instruction against the host's processor, of resuming a function through a C++ exception, of lifting VEX one half at a time. From its x87 unit: that SoftFloat can be the arithmetic, and which corner cases to look at (which NaN, which flag wins, partial remainders); each was asked of a processor before it was written here. From `src/runtime/unwind.cpp`: which instructions an epilogue has; ours (`runtime/unwind_msvc.cpp`) follows what `RtlVirtualUnwind` answers |
| [NightSightProductions/Recomp-Framework](https://github.com/NightSightProductions/Recomp-Framework) | `71aa9fae79a0b9bcdca6d847e604cc7819c933ec` | MIT, with a sentence on not redistributing code made from a game | how functions, jump tables and Microsoft's exception tables are found; memory ordering on ARM; which strings and lengths try a string compare (`tests/pcmpstr_test.c`); from `win64/runtime/cxxeh.c`, what the fields of the C++ tables mean and which cases there are (`runtime/frame_handler3.cpp`, `frame_handler4.cpp` are our own) |
| [wie-project/PS4Recomp](https://github.com/wie-project/PS4Recomp) | `d0f891f49a6ecacb540510b0ad6209d707784a95` | **GPL-2.0-or-later** | facts only: the quirks of PlayStation 4's `.eh_frame_hdr`, the `ret` whose stack pointer moved, which instructions titles use. No code |
| [FEX-Emu/FEX](https://github.com/FEX-Emu/FEX) | `1a5f14aa06f4afc078faaf7ac24455f6da3680b3` | MIT | semantics of corner cases; that an atomic operation on an unaligned address can be one on the aligned word around it; its `unittests/ASM` can be read from a checkout, they are not copied |
| [box64](https://github.com/ptitSeb/box64) `f6182e5a`, [blink](https://github.com/jart/blink) `5d4016be`, [remill](https://github.com/lifting-bits/remill) `66c488c9` | | MIT, ISC, Apache-2.0 | semantics, to settle a doubt |

Public documents: AMD64 Architecture Programmer's Manual, volumes 1 to 5; AMD's BKDG for family 16h models 00h-0Fh; Intel SDM volume 2; System V AMD64 psABI; Microsoft's pages on the x64
calling convention and exception handling, and on the PE format; the Itanium C++ ABI on exceptions; the Linux Standard Base and DWARF 4 on `.eh_frame`. For what PlayStation 4's files do with
`PT_GNU_EH_FRAME` and relro, shadPS4 too (in [THIRD_PARTY_PS4.md](THIRD_PARTY_PS4.md)): facts, no code (`image/elf.cpp`, `image/eh_frame.cpp`).

## Doubts for the owner

- **Recomp-Framework**: its `LICENSE` is the MIT text followed by a paragraph that forbids redistributing code generated from a game's executable. That is about the tool's output; nothing
  of it is in the tree today. It matters only if a piece is brought (its handler for `__CxxFrameHandler3`, `win64/runtime/cxxeh.c`).
- **box64** `src/emu/x64primop.c` carries an older permission notice (SciTech's "Realmode X86 Emulator Library") inside an MIT repository: the header stays if any of it is ever brought.
- **The Jaguar's tables for `rcpps` and `rsqrtps`** are published nowhere under a licence. The module computes the correctly rounded value instead; a title that depends on the exact bits
  needs somebody to measure them.
