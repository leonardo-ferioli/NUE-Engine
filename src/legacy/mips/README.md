# The MIPS consoles: PlayStation, PlayStation 2, PSP, Nintendo 64

Step 7 of [docs/ROADMAP.md](../../../docs/ROADMAP.md). This folder is what the four share: one static recompiler, `nue_mips_recomp`, and `nue_legacy_mips`, the small library that its output and the
consoles' modules need while a game runs. Each console is a set of modules in `src/legacy/<console>/`; what several of them share besides the processor is a module too.

```
 a console's own files          its loader's tool             nue_mips_recomp                     the game's program
 (PS-X EXE, ELF, IRX,    ->    nue_<console>_program    ->   decode, analyse, emit    ->    <name>.0.cpp ... <name>.module.cpp
  PRX, cartridge image)         <game>.nmp                    + a TOML file                        |
                                                                                                   v
        loader (again, at run time) -> guest memory  <->  bridge (Machine)  <->  recompiled code
                                                             |
                                    system, graphics, sound, input, network: devices, services, libraries
```

## Modules

Every module is OFF by default, has its own option, library and tests, and brings only what it depends on ([consoles.cmake](consoles.cmake)). `NUE_WITH_LEGACY_PS1` (and `_PS2`, `_PSP`, `_N64`) turns on a
whole console.

| Module | Folder | Depends on |
|---|---|---|
| `mips` | `src/legacy/mips` | `nue::nue` |
| `mips_interp` | `src/legacy/mips/interp` | `mips`: an interpreter, the reference of the tests |
| `raster`, `raster_bgfx` | `src/legacy/raster`, `raster/bgfx` | nothing of a console: the renderer that command streams draw through; steps 8 and 9 of the roadmap build on it too |
| `spu` | `src/legacy/spu` | nothing of a console: the voice, envelope and reverb of the three PlayStations |
| `disc` | `src/legacy/disc` | nothing of a console: disc images and ISO 9660 |
| `host_sound`, `host_sockets` | `src/legacy/host_sound`, `host_sockets` | nothing of a console: the way to NUE's mixer, and the sockets of this machine. Shared with the PowerPC consoles, which have the same headers |
| `ps1_*` | `loader gte bridge system gfx audio input net` | see [consoles.cmake](consoles.cmake) |
| `ps2_*` | `loader bridge vu vu_recomp system iop gfx audio input net` | the vector units and the I/O processor's kernel are modules of their own: graphics needs the first and not the kernel, a game without drivers of its own does not need the second |
| `psp_*` | `loader bridge system gfx audio media input net` | `media`: films, pictures, fonts |
| `n64_*` | `loader bridge rsp rsp_recomp system gfx audio input net` | `rsp` runs microcode, for audio and for the low road of graphics |
| `ps2_vu_recomp`, `n64_rsp_recomp` | | the second processors' programs translated to C++ by a tool, for speed; without them the same programs are interpreted |

A module that is a device or a service depends on headers of its console (`include/nue_legacy/<console>/<console>.hpp`: interfaces, no code), never on the bridge's library. So the sound of a console builds and
is tested with no processor at all, and whoever makes a program connects the pieces: `include/nue_legacy/<console>/console.hpp` does it for the whole console.

A new file needs no change in CMake: `nue_legacy_module()` finds sources, `tools/<name>.cpp` (a program `nue_<console>_<name>`) and `tests/legacy/<console>/<part>/test_<name>.cpp` by their names.

## The contract of the run time

Headers in `include/nue_legacy/mips/`, in the order to read them:

| Header | What it fixes |
|---|---|
| `registers.hpp`, `profile.hpp` | registers of 32, 64 and 128 bits behind the same functions (`lo32`, `set32`, `lo64`, `set64`); the processors |
| `context.hpp` | the state of a guest thread for each processor; what `ctx.pc` means and when |
| `host.hpp` | `Host<Context>`: every way out of recompiled code, implemented by the console's bridge; `fatal()` |
| `memory.hpp` | a console's `Memory` structure (byte order, fold, device ranges); loads and stores |
| `module.hpp`, `function_table.hpp` | what the tool writes about its code; how an address becomes a function, code that moves or is replaced, imports |
| `recomp.h` | the words that generated code is written in, and the shape of a generated function |
| `rounding.hpp` | who sets the host's rounding mode when guest and host take turns (Nintendo 64, PSP) |
| `ops/*.hpp` | what one instruction means when it is more than a line of C++, one header and one namespace for each group (`ops::fpu`, ...): used by generated code and by the interpreter |
| `abi.hpp` | host functions for the guest (`guest_function<Env, &f>`) and guest calls from the host (`call_guest<Env>`), for o32, eabi32 and eabi64 |
| `clock.hpp`, `strand.hpp` | guest time and what happens later; one host stack for each guest thread |
| `device.hpp`, `bus.hpp` | devices with registers, and what a device may ask of its machine |
| `endian.hpp`, `program.hpp`, `elf.hpp` | `be<T>`, `le<T>`; a guest program between the loaders and the tool (`.nmp`); ELF32 for MIPS |

## Decisions

- **A guest call is a host call.** A recompiled function returns with `return`; a guest thread has a host stack of its own (`Strand`), and one runs at a time. With `checked_returns` every call also compares
  where the guest really went (`ctx.pc`) with where it was expected, one compare for each call. `longjmp`, returns from interrupts and coroutines then work without anybody naming them, and a function can be
  entered at any of its labels. PlayStation and PlayStation 2 need it, because their programs contain such code; PSP and Nintendo 64 can do without when the system answers those calls.
- **Guest time is counted.** With `checkpoints` the code charges its cost to the clock and stops at a checkpoint when something is due, also inside a loop that waits for memory to change. Two runs with the
  same input are the same run. Holding the game to real time is one event (the vertical blank). Whoever makes something urgent (an interrupt that can be taken, a better thread) calls `Clock::attention`, and
  the running code stops at its next checkpoint instead of at the next event.
- **A jump to another function is a jump of the host** (`musttail` of clang), so programs that never return do not use up the stack.
- **Memory is folded, not mapped twice.** All four consoles see their memory at several addresses and `nue/vm.h` cannot map a page twice, so the console's `Memory::fold` is one AND in each access. If the core gets
  aliases ([docs/REQUESTS_mips.md](../../../docs/REQUESTS_mips.md)) the fold becomes the identity and nothing else changes.
- **The Nintendo 64's memory is big-endian, byte for byte.** The same as Xbox 360 here, so images, ROM copies and structures are what a dump of the console shows. N64Recomp and RT64 keep host-order words
  instead: what is brought from them is adapted.
- **Code is known by section and offset.** Overlays share addresses. The table changes when bytes arrive in memory, and `CodeSection::hash` or `key` says which code they are.
- **Code that nobody saw at build time has no translation.** It stops with its address (`Host::missing`). An interpreter for it (`interp/`) exists as the reference of the tests; using it in a game is the
  project's choice and the owner's to allow by default.
- **No GPL code**, in the tool either: the decoder is rabbitizer (MIT). See [docs/THIRD_PARTY_MIPS.md](../../../docs/THIRD_PARTY_MIPS.md).

## The tool

`nue_mips_recomp <config.toml>`; every key is described in [config/config.hpp](config/config.hpp). It ends with an error and the list of addresses when a word is not an instruction of the processor, a branch
leaves the program or an instruction has no translation, unless `allow_unresolved` says otherwise.

| Folder | What | State |
|---|---|---|
| `decode/` | one decoder for everybody, on rabbitizer, and the questions of delay slots | written; `nue_test_legacy_mips_decode` |
| `config/` | the TOML file | written |
| `analyse/` | functions, labels, jump tables | not written yet |
| `emit/` | `unit.hpp`: rules and tools of a group of instructions; `groups.hpp`: the groups; one file for each | contract; the groups are not written yet |
| `runtime/` | the library `nue_legacy_mips` | written, but the ELF reader; `nue_test_legacy_mips_contract`, `_registers`, `_runtime` |

## Tests

Guests are assembled in C++ by the tests (`tests/legacy/mips/asm/assembler.hpp`) and go through the whole path: `nue_mips_guest()` in a `guests.cmake` runs the maker, the tool and the compiler. A device is tested
alone with `tests/legacy/mips/support/test_bus.hpp`. CI: `.github/workflows/legacy-mips.yml`, with clang on Linux (x64 and ARM64) and Windows, all modules
together and each one alone, and built for Android.
