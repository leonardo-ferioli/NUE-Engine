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
| `config/` | the TOML file, the program it means; `config_copies.cpp`: what is known about code holds where the game copies it to | written; `nue_test_legacy_sh_emit_config`, `_pipeline_programs_*` |
| `analyse/` | functions, blocks, literals, jump tables ([README](analyse/README.md)); `modes.hpp`: which form of a floating point instruction runs, a package of its own | written; `nue_test_legacy_sh_analyse*` |
| `emit/` | the C++: below | written for all that is not floating point; `nue_test_legacy_sh_emit_text`, `_pipeline_*` |
| `runtime/` | the library `nue_legacy_sh` | written; `nue_test_legacy_sh_contract_sh2`, `_contract_sh4`, `_ops` |

### What comes out

`<name>.h` (which processor, the console's header, every function, `extern const CodeModule <prefix>module`), `<name>.<n>.cpp` (the functions of each section by address, `files` for a section that has code) and
`<name>.module.cpp` (where the functions are, and the bytes that each section is known by). A file whose text is the same is left alone, so the compiler sees only what changed.

A function is `sub_XXXXXXXX`, or what somebody called it. A name that the host's libraries have or that is a word of C++ gets `guest_` in front, and so does one that begins with `_`; of two functions with one name the later gets
the name of its section in front. `sub_X` is weak: a port that defines its own takes its place everywhere, and `sub_X_original` stays callable.

### How it is written

| Files of `emit/` | What |
|---|---|
| `function`, `flow_function.hpp` | the driver: labels, blocks, comments, hooks, the switch that enters a function in the middle |
| `flow_jump` | jumps, calls, returns, delay slots, jump tables |
| `flow_time`, `flow_cost.hpp` | time and checkpoints; what an instruction costs |
| `unit`, `groups.hpp` | what a group of instructions works with |
| `integer`, `memory`, `system` | the groups; the meaning of what takes more than a line is in `ops/integer.hpp` and `ops/status.hpp` |
| `fpu`, `vector` | floating point: the package of the FPU |
| `output`, `out_*` | names, files, the module |

- **Delay slots.** What decides a jump is read first, a call writes PR, the slot runs, then the jump uses what was read. An instruction that is a slot and a target is written twice. On the SH-2 a literal in a slot is counted from
  where the jump goes: a constant when that is known, computed from the register when it is not. The SH-4 refuses it, and so does the tool.
- **Time.** Every instruction costs one cycle, a product two (`flow_cost.hpp`, for an interpreter too). A straight piece charges its cost where it ends, on every way out, so the count is exact whatever way the program takes. Checkpoints
  are before jumps backwards and at the start of functions that call, loop or go on in another function: every way back to the same place passes one.
- **An address that is a constant** is read like any other: `Memory::direct` is a constant expression, and the compiler drops the way that is not taken. Nothing in the tool has to know where a console's memory is.
- **`sleep` in a delay slot** stops with the jump done: the host gets the destination, and the function returns to whoever runs it.
- **A jump to where no function begins** can be a return written by hand (`sts pr,r1` ... `jmp @r1`). The frames look for the label, as after any call; nothing stays on the host's stack.

### Coverage

| Group | Implemented | Accepted, without effect | Missing |
|---|---|---|---|
| control | the 12 jumps, calls and returns, `trapa`, `sleep`, `pref` (a store queue is the console's), `rte` of both processors | | |
| integer | all 62 rows: moves between registers, arithmetic, comparisons, logic, shifts, products, steps of a division | | |
| memory | all 44 rows: loads and stores in every addressing form, literals, `mova`, `mac.w`, `mac.l`, `tas.b`, the byte forms with GBR, `movca.l` (a store), `ocbi`, `ocbp`, `ocbwb` (the host is told) | | |
| system | all 49 rows: `ldc`, `stc`, `lds`, `sts` of every register but FPSCR and FPUL, the banked registers, T, S and MAC | `nop`; `ldtlb`: the memory management unit is off | |
| floating point | | | the 39 rows of the FPU, `fpu.cpp` and `vector.cpp`: another package. A program for the SH-2 never asks for them |

Where it differs from the processors: no address error (an access that is not aligned is made, or goes to the host), no illegal instruction exception (the tool reports the word, or the program stops there), privileged instructions
run in user mode, and the time is the count above, without caches, waiting for memory or the second pipeline of the SH-4.

## Tests

Tests assemble their guests in C++ (`tests/legacy/sh/asm/assembler.hpp`) and send them through the whole path: `nue_sh_guest()` in a `guests.cmake` runs the maker, the tool and the compiler. A device is tested alone
with `tests/legacy/machine/support/test_bus.hpp`. CI: `.github/workflows/legacy-sh8.yml`, with clang on Linux (x64 and ARM64) and Windows, all modules together and each one alone, and built for Android.

| Test | Checks | Where the expected results come from |
|---|---|---|
| `isa`, `ops` | the table and its decoder; the operations of `ops/` | words assembled by hand; wider numbers and whole divisions |
| `contract_sh2`, `contract_sh4` | the words of generated code, on functions written by hand | worked out by hand |
| `analyse*` | [analyse/README.md](analyse/README.md) | addresses counted by hand |
| `emit_text` | the text of the emitter on analyses written by hand: time, idle loops, refused slots, where blocks go on, names, hooks; files that did not change; copies in the configuration | the text itself |
| `emit_config` | sections from files, seeds, hashes, copies, and every way in which a configuration can be wrong | worked out by hand |
| `pipeline_sh2`, `_sh4` | translated functions that run: every delayed jump with a slot that changes what the jump read, a slot that is a target, literals in slots (SH-2), `setjmp` and `longjmp`, a return that skips a level, returns by hand, two tasks on two stacks, interrupts in loops, in handlers and with an `rte` to elsewhere, `ldc ...,sr` also in a slot, `trapa`, `sleep`, loops that wait for memory and for a device, the exact time, code past the cache, store queues, the cache as memory, hooks, a function that the test replaces, divisions; code that could not be translated stops at its address | the listing of the first guest, assembled and run by hand in another model (research); C++ |
| `pipeline_plain_*` | the same without a clock, in flat memory, literals read from memory | the same |
| `pipeline_cases_*` | every row of integer, memory and system, with different registers, twice the same, r0 and r15, alone and in the slot of `rts`, from 16 states each: registers, memory, accesses to devices in their order, time | a second model of the instructions, `pipeline_model.hpp`, which shares nothing with `ops/` |
| `pipeline_programs_*` | two programs at one address, one of which writes its own data; a stub that is patched, copied and run | worked out by hand |
| `bad_code`, `bad_slot`, `missing_file` (and `_fails`) | the tool says what is wrong and where, and its exit code stops a build | |

## Origin

`isa/table.inc` from [shared-ptr/sh_insns](https://github.com/shared-ptr/sh_insns) `d279fa0` (MIT), and from its "issue" column the costs of `emit/flow_cost.hpp`. The driver of the emitter, one text for each jump with its slot
inside, is after [DCRecomp/BlueStingerRecomp](https://github.com/DCRecomp/BlueStingerRecomp) `13b7b8f63880fad1c19e9e70a9b12872ee425239`, `translator/codegen/codegen.cpp` (MIT): `emit/flow_jump.cpp`; `ops/integer.hpp` has the idea of one
inline function for each instruction from its `runtime/cpu/sh4_ops.h`, with the rules of `mac.w`, `mac.l` and 64-bit sums that the family's research found right. What the analysis took is in its own README. Texts in
[licenses](licenses).
