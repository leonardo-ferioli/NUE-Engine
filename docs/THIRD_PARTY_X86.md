# Third-party code in the x86 family (`src/legacy/x86`)

What the recompiler of 32-bit x86 and its run time take from other projects. The consoles have registers of their own: [THIRD_PARTY_XBOX.md](THIRD_PARTY_XBOX.md).

## Copied into the tree

| Component | Where | Origin | Licence | In a game? |
|---|---|---|---|---|
| Zydis (decoder, encoder, formatter) | `src/legacy/x64/third_party/zydis`, one copy for the two x86 families | [zydis](https://github.com/zyantific/zydis) `a2278f1d254e492f6a6b39f6cb5d1f5d515659dc` (v4.1.1), untouched | MIT | no (tool and tests) |
| Zycore | `src/legacy/x64/third_party/zycore` | [zycore-c](https://github.com/zyantific/zycore-c) `0b2432ced0884fd152b471d97ecf0258ff4d859f`, untouched | MIT | no (tool and tests) |
| What the x87 functions answer to zeros, infinities, NaNs and arguments out of range, and the partial step of `fprem` | `src/legacy/x86/runtime/x87_{atan,log,exp,remainder}.cpp`, adapted | `src/runtime/x87.cpp` of [x86recomp](https://github.com/Awis13/x86recomp) `1c90fe3a5dad37d0cca551fc9c8ab66a106ede1e` | MIT, `src/legacy/x86/licenses/x86recomp-MIT.txt` | yes |
| Which places can begin a function, the walk that a bad byte refuses, the shapes and bounds of jump tables, the order of the searches | `src/legacy/x86/analyse/{guess,seeds,jump_tables,discovery,functions}.cpp`, adapted | `tools/recomp/analysis.cpp` of [XboxXBERecomp](https://github.com/TGP482/XboxXBERecomp) `5698638aed5cdd76975d1d3071adb2d395d1a8e5` | MIT, `src/legacy/x86/licenses/XboxXBERecomp-MIT.txt` | no (tool) |
| The offsets inside `FuncInfo` and how a catch block names the place where its function goes on | `src/legacy/x86/analyse/exception_tables.cpp`, `exceptions.cpp`, adapted | `Analysis::EhContinuations` in `tools/recomp/analysis.cpp` of [XboxXBERecomp](https://github.com/TGP482/XboxXBERecomp) `5698638aed5cdd76975d1d3071adb2d395d1a8e5` | MIT, `src/legacy/x86/licenses/XboxXBERecomp-MIT.txt` | no (tool) |

Used from the Xbox 360 module's folder, one copy in the tree ([THIRD_PARTY_X360.md](THIRD_PARTY_X360.md)): fmt and toml++ (tool). simde stands on the include path of
`nue_legacy_x86` and nothing uses it: MMX and SSE are NUE's own, on clang's vectors (`mmx.h` says why).

The commit "x86: the outside code its modules start from, untouched" is the untouched copy.

`runtime/fiber.cpp` and `include/nue_legacy/x86/fiber.hpp` are NUE's own, after `src/legacy/xone/kernel/fiber_switch`. The CMake functions follow those of
`src/legacy/ppc/cmake`.

## To be brought or adapted by the packages

Each gets a row above when it is in the tree. The licence texts of the first and third are already in `src/legacy/x86/licenses/`, because several packages adapt
from them; whoever joins the packages removes a text that nothing uses.

| Repository | Commit | Licence | For |
|---|---|---|---|
| [x86recomp](https://github.com/Awis13/x86recomp) | `1c90fe3a5dad37d0cca551fc9c8ab66a106ede1e` | MIT | flag helpers. Comparing instructions with the processor became a 32-bit program of NUE's own (`tests/legacy/x86/insn/oracle`) |
| [XboxRecomp2](https://github.com/Sewer56/XboxRecomp2) | `79656dba7b2dc69dae8f3dd288dc1b5ea926ace9` | MIT in each crate | speed passes (Rust: the ideas) |
| [xboxrecomp](https://github.com/sp00nznet/xboxrecomp) | `e71693bb389e604cefd2f39dc35cc18b1a8ff5c2` | MIT, except files listed in its `NOTICE` | nothing so far: the rounding to 24 bits is NUE's own (`x87.h`), on the bits of the double |
| [XboxRecomp](https://github.com/FoxWorkshop/XboxRecomp) | `d9a80ed8add0adf38300226ffb00cf0bb8a521d7` | MIT (hedge-dev and contributors) | the XenonRecomp of this processor, in one file of 244 KB, for x86 hosts and with x87 in `long double`: a second opinion on single instructions |

## Read from a checkout by a job, not in the tree

`.github/workflows/legacy-x86-suites.yml` fetches these at the commits given, for tests; nothing of them is in NUE or in what a game is built from.

| Repository | Commit | Licence | For |
|---|---|---|---|
| [FEX](https://github.com/FEX-Emu/FEX), `unittests/32Bit_ASM` | `1a5f14aa06f4afc078faaf7ac24455f6da3680b3` | MIT | 228 programs in 32-bit assembly with the registers they end with; `tests/legacy/x86/insn/suites/fex_make.cpp` reads them |
| [80386](https://github.com/SingleStepTests/80386), `v1_ex_real_mode` | `96d4dca7dca4111928391204e0bec7b15ebae757` | data public domain, software MIT | instructions recorded from an Intel 386EX; `moo_make.cpp` beside it reads the files, written from the description of the format in [moo](https://github.com/dbalsom/moo) `c10d0ec4bdced76b23907dd295ec4c79680df31c` (MIT), without its code |

## Read, not copied

Cxbx-Reloaded (GPL-2.0), xemu and QEMU (GPL-2.0), Bochs (LGPL-2.1), SSX3-recomp (GPL-2.0), ngbrecomp (GPL-3.0): what a processor or a title does, never their code.

## Licence doubts

| Component | Doubt |
|---|---|
| XboxRecomp2 | the licence file at the root is the MIT text with year and name not filled in; the files of the crates are complete |
| CORE-MATH | not brought: its functions reduce with the exact pi and the x87 with one of 66 bits, so the kernels are NUE's own (`runtime/x87_trig.cpp` and its neighbours). MIT according to a project that uses it; its server answered with a waiting page and its licence file was not read |
| Recomp-Framework | a sentence after the MIT text asks not to redistribute code made from a game. Nothing of it is used |

## Pending for the owner

The last bits of `rcpps`, `rsqrtps` and the x87 transcendental functions as a Pentium III gives them exist only in Bochs (LGPL-2.1). NUE gives the correctly rounded or the
accurate value instead.
