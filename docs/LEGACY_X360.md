# Xbox 360 module (`legacy_x360`)

Status: **the recompiler and the memory bridge work on a synthetic test guest. No Xbox 360 game has been run on NUE.** Option:
`-DNUE_WITH_LEGACY_X360=ON` (off by default). Origin and licences: [THIRD_PARTY_X360.md](THIRD_PARTY_X360.md).

```
 default.xex + config.toml -> nue_x360_recomp -> C++ -> your game project -> nue::legacy_x360 -> nue::nue
                              (developer's PC)                              (headers: ppc_context.h, guest.hpp)
```

## Layout

| Folder of `src/legacy/x360` | What it is |
|---|---|
| `recomp/` | PowerPC to C++ emitter and the `nue_x360_recomp` tool |
| `analyse/` | function boundaries and jump tables, and the `nue_x360_analyse` tool |
| `loader/` | XEX and ELF loading, title update patches, kernel export names |
| `disasm/` | PowerPC disassembler (GPL, tools only) |
| `include/nue_legacy/x360/ppc_context.h` | CPU state and the macros the generated code uses |
| `include/nue_legacy/x360/guest.hpp` | puts the image and the indirect-call table in an `ArenaMemory`; big-endian access |
| `tests/pipeline/` | end to end on a guest assembled by the test itself: no game data |
| `tests/instructions/` | Xenia's PowerPC instruction tests |

## Recompile a game

```
nue_x360_recomp config.toml src/legacy/x360/include/nue_legacy/x360/ppc_context.h
```

```toml
[main]
file_path = "default.xex"          # paths are relative to this file
out_directory_path = "ppc"
auto_switch_tables = true          # find jump tables
data_function_starts = true        # functions reached only through a pointer
emit_analysis_path = "analysis"    # freeze what the analysis found
```

It ends with an error when an instruction or a branch could not be translated, and lists each one. All options are the fields of
`recomp/recompiler_config.h`; ReXenon's README describes them.

## Run the generated code

```cpp
#include "ppc_recomp_shared.h"              // generated
#include "nue_legacy/x360/guest.hpp"

auto memory = nue::legacy::ArenaMemory::create(nue::legacy::x360::arena_config());
nue::legacy::x360::load(*memory, NUE_X360_IMAGE_LAYOUT(), image, image_bytes, PPCFuncMappings);
PPCContext ctx{};
ctx.fpscr.loadFromHost();
ctx.r1.u64 = stack_top;
_xstart(ctx, memory->base());
```

`image` is the decrypted, decompressed image, not the XEX file. Compile the generated code with clang and `-fno-strict-aliasing`.

## Missing

| Piece | Notes |
|---|---|
| Kernel (`xboxkrnl`) and `xam` imports | the generated code calls them by name; nothing implements them yet |
| Threads, thread-local storage, exceptions | `GuestCpu` is an x86 contract; PowerPC needs its own |
| Physical memory views | the console shows the same memory at 0xA0000000, 0xC0000000 and 0xE0000000; `nue/vm.h` cannot map one page twice |
| Runtime image loading | `loader/` is part of the tools; a game needs a loader without the GPL disassembler |
| Graphics | the console's Direct3D is linked into each game; shaders, EDRAM and tiled textures |
| Audio | XMA decoding |
| arm64 | the recompiled test guest compiles with the Android NDK; not run by us |

## Tests

```
cmake --preset windows-x64 -DNUE_WITH_LEGACY_X360=ON
cmake --build --preset windows-x64
ctest --preset windows-x64 -R legacy_x360
```

The instruction tests need a Xenia checkout and Windows; the results go to `build/x360-instructions`:

```
cmake --build --preset windows-x64 --target nue_x360_instruction_driver
python -I src/legacy/x360/tests/instructions/run.py --xenia <xenia checkout>
```

With the tests of `xenia-project/xenia` (2026-12-21): 1476 of 1478 pass. The two failures are `vupkd3d128` with the most negative input
(short 0x8000, 10-bit 0x200): the console gives a NaN, we give a number just below 3.0.

With the larger set of `xenia-canary` (`1f42b6c`, 170,464 tests): 142,292 pass, 28,170 fail, 2 are unimplemented. The 167,636 generated ones give the
same totals as ReXenon published (139,525 pass). Most failures involve NaN inputs or only the CR bits, see its README.

## Changes from ReXenon so far

- `ppc_half_to_float` exists. ReXenon emits calls to it for 16-bit float unpacks and leaves the definition to each port.
- Reading FPSCR on arm64 gives the right rounding mode. ReXenon reads "up" as "down" and the other way round, because arm64 numbers them opposite to x64.
- A missing or unknown input file is an error message instead of a crash.
- Own names, build files and tests; the instruction test runner has no fixed paths.
