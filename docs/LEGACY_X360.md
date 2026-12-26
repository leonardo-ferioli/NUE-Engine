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
| `audio/`, `include/nue_legacy/x360/xma_unit.hpp` | the console's XMA unit for the host of a recompiled game: `nue::legacy_x360_xma` |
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

## XMA unit

The console decodes XMA in hardware. A game (through the XDK's audio library linked into it) gets contexts of 64 bytes from `XMACreateContext`, fills them and writes a few
registers. `XmaUnit` (`nue_legacy/x360/xma_unit.hpp`, library `nue::legacy_x360_xma`) is that hardware. It needs one host pointer, the address of physical address 0:

```cpp
#include "nue_legacy/x360/xma_unit.hpp"
using nue::legacy::x360::XmaUnit;

XmaUnit::Desc d;
d.physical = base + 0xA0000000;                              // where the port keeps physical memory; physical_bytes is 512 MB by default
std::unique_ptr<XmaUnit> unit = XmaUnit::create(d);
unit->set_context_array(array & 0x1FFFFFFF);                 // at start-up: 320 contexts of 64 bytes, zeroed, not at physical address 0

std::thread worker([&] { while (running) if (!unit->work()) unit->wait(5); });

// stores to hardware registers: the generated code uses PPC_MM_STORE_U32 for them. After the plain store:
if (address - XmaUnit::kRegisterBase < XmaUnit::kRegisterBytes) unit->write_register(address, value);   // value as the macro gets it

// XMAReleaseContext(i):
unit->clear(i / 32, 1u << (i % 32));
```

| Register | Effect |
|---|---|
| `0x7FEA1800` | physical address of the context array. The game reads it, see below |
| `0x7FEA1818` | context being decoded; the game waits here after a lock. It may stay 0: `lock()` returns when the unit is out of the context |
| `0x7FEA1940` + 4 g | kick: the unit may work on the contexts of group g (little-endian word, bit n = context 32 g + n) |
| `0x7FEA1A40` + 4 g | lock: the unit leaves them |
| `0x7FEA1A80` + 4 g | clear: lock, and empty them |

Two things a port has to get right about the context array:

- A game may read `0x7FEA1800` itself, with `lwbrx`, and before its first `XMACreateContext` (one game does). So allocate the contexts at start-up and store their physical address in
  guest memory at that register in little-endian order. A plain load does not go through `XmaUnit`; code that sends loads there gets the same value from `read_register`.
- Physical address 0 means "no array yet" to `XmaUnit`: kicks are then ignored without a message. If the port's physical allocator starts at 0, keep the first page out of it.

Threads: one thread calls `work()` and `wait()`; everything else may be called from any thread. `lock()` and `clear()` wait at most for the frame being decoded. `work()`
takes no lock and allocates only when more contexts play at the same time than ever before (about 10 KB each; `stats().voices` counts them). A cleared context gives its
memory to the next one that starts.

A kick wakes `wait()` only when it is urgent: a new context, or less left in the ring than half of it or than the game takes in three kicks. Other kicks
leave a mark, and the next wake-up works on all marked contexts in one go (`stats().wakes` counts the wake-ups). A game that reads the ring without a kick is noticed at the
timeout, so keep it at a few milliseconds.

What it does: both input buffers with frames that cross them, the output ring with its "full" state, loops with subframe exact start and end, sample rate and stereo bits,
a decode position set by the game, bad data and bad addresses. Loops are seamless.

Known differences and gaps:

- The ring receives whole 128-sample subframes on the encoder's time line, so that loop points are exact. The last two subframes of a frame are only complete with the next
  frame and arrive with it. How many samples the real hardware holds back is unknown to us.
- `stop_when_done`, `interrupt_when_done` and the error fields of the context are not used; a damaged frame becomes silence and is counted in `stats()`.
- When the input runs dry and the ring is empty, the end of the last frame is played faded out instead of waiting for more input.
- Loop points must be in the buffer that is being decoded.

Tests: `nue_legacy_x360_xma_unit` (streams made by the test). Also checked outside the repository with 5013 XMA sounds of one game, 3324 of them with loops: whole, in random
pieces of 1 to 5 packets and looped, the ring receives exactly the samples of the frame decoder. In that game's port, one minute of play decoded 202,345 frames
with none damaged, 513 loops and no gaps (reported by the port on 2026-12-24, Windows x64).

## Missing

| Piece | Notes |
|---|---|
| Kernel (`xboxkrnl`) and `xam` imports | the generated code calls them by name; nothing implements them yet |
| Threads, thread-local storage, exceptions | `GuestCpu` is an x86 contract; PowerPC needs its own |
| Physical memory views | the console shows the same memory at 0xA0000000, 0xC0000000 and 0xE0000000; `nue/vm.h` cannot map one page twice |
| Runtime image loading | `loader/` is part of the tools; a game needs a loader without the GPL disassembler |
| Graphics | the console's Direct3D is linked into each game; shaders, EDRAM and tiled textures |
| Audio | XAudio's driver calls (`XAudioRegisterRenderDriverClient` and so on) are left to the port; XMA decoding exists, see below |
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
