# The SuperH consoles: Dreamcast, Saturn

Step 9 of [docs/ROADMAP.md](../../../docs/ROADMAP.md), with the Game Boy and the Color ([src/legacy/sm83](../sm83/README.md)). This folder is what the two consoles with a SuperH processor share: one static
recompiler, `nue_sh_recomp`, and `nue_legacy_sh`, the small library that its output and the consoles' modules need while a game runs. Each console is a set of modules in `src/legacy/<console>/`.

```
 the game's disc         its loader's tool             nue_sh_recomp                      the game's program
 (GDI, CUE, CDI, CHD)  ->  nue_<console>_program  ->  analyse, emit  ->  <name>.0.cpp ... <name>.module.cpp
                           <game>.nshp                 + a TOML file               |
                                                                                   v
     loader (again, at run time) -> guest memory  <->  bridge (Machine)  <->  recompiled code
                                                             |
                                     system, graphics, sound, input, network: devices and services
```

## Modules

Every module is OFF by default, has its own option, library and tests, and brings only what it depends on ([consoles.cmake](consoles.cmake)). `NUE_WITH_LEGACY_DREAMCAST` and `NUE_WITH_LEGACY_SATURN` turn on a whole
console.

| Module | Folder | Depends on |
|---|---|---|
| `machine` | `src/legacy/machine` | nothing: guest time, devices, the bus. All four consoles of the step |
| `sh` | `src/legacy/sh` | `machine` |
| `sh_interp` | `src/legacy/sh/interp` | `sh`: an interpreter, the reference of the tests |
| `m68k` | `src/legacy/m68k` | nothing: a 68000, for the Saturn's sound |
| `chd` | `src/legacy/chd` | `disc`: compressed disc images, for every console with a disc |
| `raster`, `disc`, `host_sound`, `host_sockets` | declared by the [MIPS consoles](../mips/README.md) | nothing of a console: the renderer that command streams draw through, disc images, the way to NUE's mixer, sockets |
| `dreamcast_*` | `loader bridge system gfx arm7 audio input net` | see [consoles.cmake](consoles.cmake). `arm7` runs the game's own sound driver and is tested without the sound chip |
| `saturn_*` | `loader bridge system gfx audio input net` | see [consoles.cmake](consoles.cmake) |

A module that is a device depends on `machine` and on the header of its console (`include/nue_legacy/<console>/<console>.hpp`: interfaces, no code), never on the bridge or the processor. So the sound of the Saturn
builds and is tested with no SuperH at all, and whoever makes a program connects the pieces: `include/nue_legacy/<console>/console.hpp` does it for the whole console.

A new file needs no change in CMake: `nue_legacy_module()` ([NueLegacyModules.cmake](../mips/cmake/NueLegacyModules.cmake)) finds sources, `tools/<name>.cpp` (a program `nue_<console>_<name>`) and
`tests/legacy/<console>/<part>/test_<name>.cpp` by their names.

## The contract of the run time

Headers in `include/nue_legacy/sh/`, in the order to read them:

| Header | What it fixes |
|---|---|
| `profile.hpp`, `context.hpp` | the two processors, the status bits; the state of a processor; what `ctx.pc` means and when; parking one |
| `host.hpp` | `Host`: every way out of recompiled code, implemented by the console's bridge |
| `memory.hpp` | a console's `Memory` structure (byte order, the view that is read directly, the memories inside the processor); loads and stores |
| `module.hpp`, `function_table.hpp`, `catalogue.hpp` | what the tool writes about its code; how an address becomes a function; which of the programs that share an address is in memory |
| `interrupts.hpp`, `exceptions.hpp` | between the interrupt controller of a console and its bridge; what the processor does when an interrupt arrives, for both models |
| `recomp.h` | the words that generated code is written in, and the shape of a generated function |
| `rounding.hpp` | the SH-4's floating point mode, and who sets the host's when guest and host take turns |
| `ops/*.hpp` | what an instruction means when it is more than a line of C++, one header and one namespace for each group: used by generated code and by the interpreter |
| `abi.hpp` | host functions for the guest (`guest_function<Env, &f>`) and guest calls from the host (`call_guest<Env>`), for the conventions of Hitachi's compiler and of GCC |
| `program.hpp` | a guest program between the loaders and the tool (`.nshp`) |

## Decisions

- **A guest call is a host call, and every return is checked.** A recompiled function returns with `return` after it stored where the guest goes in `ctx.pc`; the caller compares that with what it expected, one
  compare for each call. When it differs, the frames return until somebody has a label there, and `FunctionTable::run` finds the function that has it. `longjmp`, a scheduler of the game's own that switches
  stacks, an `rte` to another task and a routine that drops its caller all work without anybody naming them.
- **No host stack for a guest task, and none for the Saturn's second processor.** All state of the guest is in the context and in guest memory; a host frame is only a guess of where its callee comes back. A
  processor is parked at a checkpoint (`sh::park`): its frames return, the other one runs, and it goes on at the label where it was.
- **Guest time is counted.** With `checkpoints` the code charges its cost to `ctx.cycles` and stops at a checkpoint when something is due, also inside a loop that waits for memory to change; a loop that only looks
  again skips to the next event (`SH_IDLE`). Two runs with the same input are the same run.
- **One compare finds main memory.** Each console's memory lies in the arena at the address programs use; the test is inline, and every other address (another view of it, a device, a store queue) is a call to the bridge, which
  folds the views. Nothing is mapped twice, and nothing is asked of the core.
- **Programs are known by their code.** The Saturn loads one program file after another at the same address. Each is translated as a section with a hash of the bytes that the translation was made from (not of its
  data, which it changes); the bridge looks when a transfer ended, when a cache was purged, and when a call finds nothing.
- **Code that nobody saw at build time has no translation.** The program stops with its address, and the address can go in the `seeds` file of the next build. The interpreter exists as the reference of the
  tests; using it in a game is the project's choice and the owner's to allow by default.
- **The SH-4's own rounding.** Recompiled code runs with results rounded towards zero, as the console starts; it is compiled with `-frounding-math -ffp-contract=off` (`nue_sh_generated_options`).

## The tool

`nue_sh_recomp <config.toml>`; every key is described in [config/config.hpp](config/config.hpp). It ends with an error and the list of addresses when something that was named cannot be translated, unless
`allow_unresolved` says otherwise.

| Folder | What | State |
|---|---|---|
| `isa/` | the instruction table (209 rows), its decoder, its text; used by the tool, the interpreter and the assembler of the tests | written; `nue_test_legacy_sh_isa` |
| `config/` | the TOML file, the program it means | written |
| `analyse/` | functions, blocks, literals, jump tables; `modes.hpp`: which form of a floating point instruction runs | the contract; not written yet |
| `emit/` | `unit.hpp`: rules and tools of a group of instructions; `groups.hpp`: the groups; one file for each | the contract; the groups are not written yet |
| `runtime/` | the library `nue_legacy_sh` | written; `nue_test_legacy_sh_contract_sh2`, `_contract_sh4`, `_ops` |

Tests assemble their guests in C++ (`tests/legacy/sh/asm/assembler.hpp`) and send them through the whole path: `nue_sh_guest()` in a `guests.cmake` runs the maker, the tool and the compiler. A device is tested alone
with `tests/legacy/machine/support/test_bus.hpp`. CI: `.github/workflows/legacy-sh8.yml`, with clang on Linux (x64 and ARM64) and Windows, all modules together and each one alone, and built for Android.
