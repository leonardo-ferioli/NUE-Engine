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
leaves the program or an instruction has no translation, unless `allow_unresolved` says otherwise: then the place stops the program when it is reached (`Host::unimplemented`). Refused in any case: a
configuration or program that cannot be read, a program for another processor, `checked_returns` for code that can be loaded anywhere (the labels are constants).

| Folder | What | State |
|---|---|---|
| `decode/` | one decoder for everybody, on rabbitizer, and the questions of delay slots | written; `nue_test_legacy_mips_decode` |
| `config/` | the TOML file, and whether it suits the program | written; the pipeline guests and the refusal tests go through it |
| `analyse/` | functions, labels, jump tables: [its README](analyse/README.md) | see there |
| `emit/` | functions as C++: below | the driver and the whole-number groups are written; `nue_test_legacy_mips_emit`, `_pipeline_*` |
| `runtime/` | the library `nue_legacy_mips` | written; `nue_test_legacy_mips_contract`, `_registers`, `_runtime`, `_rounding` |

### `emit/`: from an analysed program to C++

`output.cpp` writes `<name>.h`, `<name>.0.cpp` ..., `<name>.module.cpp` (files that did not change are left alone, so nothing is compiled again); `FunctionWriter` (`flow_writer.hpp`) writes one function, in passes until
every label that something goes to exists; the groups (`groups.hpp`) write the instructions, with the tools of `unit.hpp`.

| File | What |
|---|---|
| `function.cpp` | the walk over a function: labels, comments, hooks, the head and the end, what each piece costs |
| `control.cpp` | branches, likely branches, jumps, calls, links, jump tables, jumps through a register, a branch in the slot of a branch |
| `delay.cpp` | delay slots; the load delay of the R3000A and the I/O processor |
| `flow_constants`, `flow_ranges`, `flow_cost` | addresses that `lui` made in the same block; which addresses are devices on each console; cycles |
| `out_layout`, `out_names`, `out_header`, `out_module` | names, sections, relocations and imports of the whole output; the header; what `module.hpp` describes |
| `integer`, `muldiv`, `memory`, `system`, `gte` | the whole-number groups. The others (`fpu_*`, `r5900`, `mmi`, `vu0`, `allegrex`, `vfpu`) have packages, tests and notes of their own |

What the text does with the things that make MIPS hard to translate:

| Case | Written as |
|---|---|
| a delay slot that changes what its branch looks at | condition or target first (`taken_`, `target_`), then the link, then the slot, then the jump |
| likely branches | the slot is inside the `if` |
| `bltzal`, `bgezal` | `ra` is written whether the branch is taken or not; the register is compared before |
| `bal` to the instruction after its slot; `jal` or `bal` to a label of the same function that is no function | writes `ra` and goes on; a jump that writes `ra` |
| a slot that is a label too | written a second time under its label |
| `syscall`, `break`, a trap or an overflow in the slot of a branch | written once for each way: the host is told where the program goes on |
| a branch in the slot of a branch | a problem. With `allow_unresolved`, what a PlayStation 2 does: one instruction at the first target, then the second target |
| `jr` | a return (`ra`, or a register that the analysis knows to hold it), a `switch` over the addresses of a table that was found, otherwise a jump through the function table. With checked returns an address where no function begins goes back to the caller first (`MIPS_GO`): it may be its own |
| calls | the function by its name when it is certain which one is meant (a relocation says it, the same section, or the only one at that address), an import's slot, otherwise the function table: overlays that share an address go this way |
| running off the end, `j` to another function | a jump of the host (`musttail`) |
| a load before an instruction that reads the register (R3000A) | the old value is kept in `late_`; `lwl` and `lwr` merge with the value on its way; of two loads in a row the first is lost. Across a jump, a label and a loop: the instruction at the target is written a second time for those who bring a load along |
| an endless loop | with checkpoints the time goes on to the next event (`MIPS_IDLE`); without them it keeps an effect, so that the compiler does not take it away |
| code called or jumped to through another view of its memory (0xA0010000 for 0x80010000) | `MIPS_RESUME_AT`: the bits of `code_mask` find the label |
| sections that can be loaded anywhere | every address as `placed[section] + offset`: `lui`, `addiu`, `ori`, loads and stores with a relocation, links, jump tables |
| constant addresses | a device register, when the console's map says so, goes to `Host::device_read` and `device_write` without a test; memory loses the test |

Guest time: one cycle for an instruction, more for the multiplier and the divider (`flow_cost.cpp`; a guess for the Allegrex). A function adds up what it runs in a local variable and hands it over where it calls,
returns or jumps backwards, so that it pays for the way it took, and it can be interrupted at its start (unless it is a straight piece that calls nothing) and at every jump backwards. Caches and memory are not counted.

Names: a function keeps the name of its symbol or of the configuration, made a C identifier with the prefix before it. What the host's C library, the language or the output itself call something gets `_guest` after it (`memcpy_guest`,
`main_guest`); functions that would share a name get their section's name after it, then their address. A port replaces a function by defining it; `<name>_original` stays callable.

### Coverage

Whole numbers, by processor. "yes": translated and run by the guest named under Tests. "not run": the same text as on another processor, but no guest of this one uses it.

| | `r3000a` | `iop` | `vr4300` | `r5900` | `allegrex` |
|---|---|---|---|---|---|
| arithmetic, logic, shifts, comparisons, `lui` | yes | yes | yes, 64 bits | yes, 64 bits | yes |
| `movz`, `movn` | - | - | - | yes | yes |
| `add`, `addi`, `sub` (and 64 bits) raise and write nothing | yes | yes | yes | yes | yes |
| `mult`, `multu`, `div`, `divu`, `hi`, `lo` | yes | yes | yes, and `dmult` ... `ddivu` | `div`, `divu`, `hi`, `lo`; the multiplier with three operands and the second pair: `r5900.cpp` | yes; `madd` and family: `allegrex.cpp` |
| loads and stores, `lwl` ... `swr` (`ldl` ... `sdr`) | yes | yes | yes, big-endian | yes | yes |
| `ll`, `sc` | - | - | yes, `lld` and `scd` too | - | yes |
| branches, likely branches, links | yes | yes | yes | yes | yes |
| `syscall`, `break`, also in a slot | yes | yes | yes | yes | yes |
| the twelve traps | - | - | yes | yes | yes |
| coprocessor 0: moves, `rfe`, `eret`, `ei`, `di`, `tlb*`, `bc0f`, `bc0t` | moves, `rfe` | `mfc0` | moves of 32 and 64 bits, `tlbp`, `eret` | moves, `ei`, `di`, `bc0f` | written, not run |
| geometry engine: moves, loads, stores, commands | yes | - | - | - | - |

Accepted and without effect: `cache`, `pref`. `sync` keeps the compiler from moving memory accesses across it.

Where it differs from the processors, and what is missing:

- A load in the delay slot of a jump whose target is not known, or is another function that reads the register at once, gives its value one instruction early. The tool lists these loads as a comment at the end of the
  `analysis` file (`early_loads`).
- An address that is not a multiple of the access's size raises no exception; the access is made where it says.
- `mfc0` and `mtc0` of the R5900's performance counters (`mfps`, `mfpc`, `mtps`, `mtpc`: register 25 with a number in the low bits) are not in the decoder's tables and are reported as no instructions. So is
  `multu` with a third operand.
- `cfc0` and `ctc0` are reported as problems: none of the four processors has control registers there.
- `bc0f` and `bc0t` ask the host for the condition line with `cop0_read(ctx, 32)`, bit 0: the bridge of the PlayStation 2 answers it (are the DMA channels that were asked for done?).
- The configuration knows places by their address. Where overlays share one, a hook, a function of the host or an entry of `device_accesses` counts for each of them.
- The VR4300's quotient for a 64-bit divisor whose low half has the other sign is "meaningless" on the chip (ares) and is what the division of the two numbers gives here.

## Tests

Guests are assembled in C++ by the tests (`tests/legacy/mips/asm/assembler.hpp`) and go through the whole path: `nue_mips_guest()` in a `guests*.cmake` runs the maker, the tool and the compiler. A device is tested
alone with `tests/legacy/mips/support/test_bus.hpp`. CI: `.github/workflows/legacy-mips.yml`, with clang on Linux (x64 and ARM64) and Windows, all modules together and each one alone, and built for Android.

| Test (`nue_test_legacy_mips_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `emit` | names, the map of each console against its `Memory::is_device`, costs, constants, the text of a function word for word, sections that move, early loads, problems, what is written to which file and what is left alone | the contract (`recomp.h`, `module.hpp`) |
| `pipeline_ops` | `ops/integer.hpp`, `ops/unaligned.hpp` on registers of 32, 64 and 128 bits, both byte orders | definitions, written another way in the test: 64-bit intermediates, long multiplication, bytes moved one at a time |
| `pipeline_r3000` | checked returns and checkpoints, two output files, a prefix: loops, calls, recursion, pointers, tail calls, two million jumps, a jump table; delay slots; load delay; division; unaligned access; `longjmp`; system calls, `break` and overflow, also in a slot and answered by going elsewhere; coprocessor 0; the geometry engine's registers; guest time to the cycle, an event that ends a waiting loop, an idle loop; device registers; the uncached view; imports; two overlays at one address; hooks | delay slots, load delay and division: ps2autotests (below). Two loads in a row, `lwl` and `lwr` on their way: psx-spx and ares. Otherwise the source of each guest function |
| `pipeline_iop` | the same functions without checkpoints and without a prefix: a guest's `memcpy` and `main` beside the host's; a function replaced by the port | ps2autotests `tests/cpu/iop/{branchdelay,lsudelay,muldiv}.expected`, recorded on a PlayStation 2 |
| `pipeline_vr4300` | big-endian, no checked returns: every whole-number instruction over pairs of 17 operands, the 64-bit multiplier and divider, likely and linking branches, `ll` and `sc`, every trap over 64 pairs, `eret`, overlays, a function that the host replaces | MIPS III as arithmetic in the test; ares where the chip differs from the manual (`sra`, `mult`, `div`, `lwr`) |
| `pipeline_r5900` | 64-bit comparisons, the upper halves of the registers, loads, the divider, a recursion with doublewords on the stack, traps, `bc0f`, `ei`, `di` | ps2autotests `tests/cpu/ee/{alu,lsu,muldiv,branchdelay}.expected` |
| `pipeline_allegrex` | a module of two sections at three places, its hash wherever it is, imports, `ll` and `sc`, traps, checkpoints | the definition; division by zero as PPSSPP describes the recorded `cpu_div` of pspautotests |
| `pipeline_unresolved` | what `allow_unresolved` leaves in the output | ps2autotests for the branch in a slot |
| `tool_*` | the tool ends with a message and an error: a word that is no instruction, a branch in a slot, no program, no configuration, code that moves with checked returns | |

Not checked against hardware: guest time, the traps, the order of an exception and a delay slot.

## Origin

| What | From | Licence |
|---|---|---|
| the results of the VR4300's `mult`, `div`, `sra`, `lwr` in `ops/integer.hpp`, `ops/unaligned.hpp`, `emit/integer.cpp`; its costs in `emit/flow_cost.cpp`; the rules of the load delay in `emit/delay.cpp` | [ares-emulator/ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064`, `ares/n64/cpu/interpreter-ipu.cpp`, `ares/ps1/cpu/delay-slots.cpp`. Written again from it, not copied | ISC, (c) 2004-2025 ares team, Near et al: [licenses/ares-emulator__ares.txt](licenses/ares-emulator__ares.txt) |
| the programs of `tests/legacy/mips/pipeline_parts.hpp` (delay slots, load delay) and the expected values of `pipeline_checks.hpp`, `test_pipeline_r5900.cpp` | [unknownbrackets/ps2autotests](https://github.com/unknownbrackets/ps2autotests) `97469ffbed8631277b94e28d01dabd702aa97ef3`, `tests/cpu/{iop,ee}`: the programs assembled again, lines of the `.expected` files | ISC, (c) 2014 ps2autotests project contributors: [licenses/unknownbrackets__ps2autotests.txt](licenses/unknownbrackets__ps2autotests.txt) |
| the emitter | NUE's own. N64Recomp (MIT) was read as the model of its shape, PS2Recomp (GPL-3.0) for its design; no code of either | |
