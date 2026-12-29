# legacy_arm: the ARM family

One static recompiler for the processors of four consoles, and what its code needs to run: Cortex-A57 (Switch), ARM11 (Nintendo 3DS), ARM946E-S and ARM7TDMI (Nintendo DS),
ARM7TDMI (Game Boy Advance). Origins and licences: [docs/THIRD_PARTY_ARM.md](../../../docs/THIRD_PARTY_ARM.md). No part of it is under a copyleft licence of others.

```
 the console's file -> its loader's tool -> program folder -> nue_arm_recomp -> C++ -> your port -> nue::legacy_<console>_bridge -> nue::legacy_arm
                                            (program.hpp)     (options.toml)
```

| Folder | What it is |
|---|---|
| `cmake/`, `consoles.cmake` | how the modules of the four consoles are declared, built and tested |
| `run/common/`, `include/nue_legacy/arm/*.hpp` | `program.hpp` a guest program with no trace of its file, `stop.hpp`, `fiber.hpp`: `nue::legacy_arm_program` |
| `run/a32/`, `include/nue_legacy/arm/a32/` | the run time of 32-bit code: `nue::legacy_arm_a32` |
| `run/a64/`, `include/nue_legacy/arm/a64/` | the run time of 64-bit code: `nue::legacy_arm_a64` |
| `decode/` | the matcher over the bit patterns of `third_party/dynarmic`, for every instruction set |
| `a32/`, `a64/` | a front end each: `decode/`, `analyse/`, `emit/` |
| `tool/` | the program `nue_arm_recomp`: options, files, messages, statistics; `tool/locals/`: registers in local variables, for both sets |

## The two contracts

| | 32-bit code (`a32/context.h`) | 64-bit code (`a64/context.h`) |
|---|---|---|
| Function | `void f(A32Context& c, uint8_t* base)` | `void f(A64Context& c)` |
| Memory | flat (`base` + address) or pages with a slow path to registers | a guest pointer is a host pointer |
| A function ends | with `c.r[15]` = where the guest goes, bit 0 = Thumb | by returning |
| After a call | the caller compares that with the return address; `a32_resume` finds out about every other way back | nothing (the option `check_returns` checks) |
| What does not nest: `longjmp`, a popped frame, a guest thread that the game switches, an exception | the same comparison, or a fiber that the bridge switches | the host exception `A64Resume`, caught by the function that owns the place |
| The console answers | `A32Host` | `A64Host` |
| Host functions | `A32Code::set(key, f)` | `A64Code::set(address, a64_host<&f>)`: arguments from the signature (`a64/abi.hpp`) |
| Calling the guest | `a32_call(c, base, key, {arguments})` | `a64_call<R>(c, address, arguments...)` |

## The recompiler

```
nue_arm_recomp options.toml [--stats] [--list]
```

It ends with 0, with 1 when something is wrong with the options, the program or the code, and with 2 when it was called the wrong way. Every problem names its place, and where an option helps, the option, for
a jump table with the lines as they have to be written. `<name>.analysis.txt` beside the code has all of them, the notes, and the functions as the analysis sees them.

| | |
|---|---|
| `--stats` | functions, instructions, bytes of C++, registers in locals, problems and notes by their reason. No times and no paths, always in the same order: keep it beside the options and compare |
| `--list` | a line for each function: address, instructions, bytes of C++, registers in locals, its name in C++ and in the program |

A file whose text is the same as before is not written, so the build compiles only what changed. With `files = 0`, numbered files that a run no longer makes are removed if they begin with the tool's own line.

### Options

A TOML file; paths count from it. An unknown key, a value of the wrong kind and an option that would mean something else for this processor are errors with their line; one that does nothing for it is a note.

| Key | Default | Meaning |
|---|---|---|
| `program`, `out` | | the folder that the console's loader wrote; the folder for the C++. Both are needed |
| `files` | 1 | into how many files the code is cut, by address. `0`: as many as `functions_per_file` asks for |
| `functions_per_file` | 3000 | with `files = 0`. Files stay the same when functions are added behind them |
| `comments` | true | the instruction before the code that it became |
| `allow_problems` | false | what was not translated stops at run time instead of failing the tool |
| **what the analysis cannot see** | | |
| `entries`, `entries_file` | | functions that nothing points to; the same from a file with a hexadecimal number at the start of each line (what a run missed) |
| `[[function]]` `address`, `size` | | a size that the analysis gets wrong |
| `[[switch]]` `at`, `targets` | | a jump table that it does not find |
| `[[data]]` `address`, `size` | | data between code |
| `no_return` | | functions that never come back |
| `long_branches` | | 32-bit code: the address of a Thumb `bl` that is no call but a far jump. Whatever is at its target is then taken for a function that does not come back, for every caller |
| `landing_points` | | places in the middle of a function where the guest arrives: behind a `setjmp`, the landing pads of exceptions |
| **32-bit code** | | |
| `memory` | `"pages"` | `"flat"`: guest memory is one block of the host. The ARMv6 is always flat |
| `landings` | `"auto"` | which return points are entries of the table: `"none"` only those that a function cannot do without, `"all"` each of them, for games that switch stacks by themselves |
| `safe_points` | `"loops"` | where time passes: `"none"`, `"loops"` where a branch goes back, `"blocks"` at the end of every block, with its cycles |
| `[cycles]` | 1 each | what `"blocks"` adds up, by name: [a32/emit](a32/emit/README.md), "Time". `io_ends_block` and `all_flags` are there too |
| `extents` | false | the bytes and the checksum of each function, for code that others take the place of (overlays) |
| **64-bit code** | | |
| `check_returns` | false | stops at a callee that did not come back where it was called from |
| **speed** | | |
| `registers_as_locals` | false | general registers and flags in local variables: `true` for 6 of them in 64-bit code and all 15 in 32-bit code, or a number |
| `vectors_as_locals` | false | 64-bit code: vector registers likewise, `true` for 8, or a number |
| `calls_change` | `"all"` | with either of them: `"convention"` when every function keeps the registers that the calling convention says it keeps |

Addresses of 32-bit code carry the state in bit 0 (1 is Thumb), those of 64-bit code count from the start of the image.

### Compiling what it writes

clang, `-O2 -fno-strict-aliasing -ffp-contract=off`. Without the last one products and sums are joined where the console rounds twice.

`--stats` says how much C++ an instruction became. A compiler needs most of its time for the largest file, so cut a large program into files of some 3,000 functions (`files = 0`): they compile side by side, and a
change of one function costs one file.

## What is there

Every row was run by tests in CI on Linux (x64 and arm64) and on Windows; each page says by which, and what is refused. No commercial title is part of any test.

| 32-bit code | |
|---|---|
| ARMv4T, ARMv5TE: Game Boy Advance, Nintendo DS | everything that user programs and firmware use, in both states: [a32/emit](a32/emit/README.md) |
| ARMv6 of the ARM11: Nintendo 3DS | extensions, packing, saturation, parallel and dual instructions, exclusive accesses, `cps srs rfe`: [MEDIA.md](a32/emit/MEDIA.md). `setend be` is refused |
| VFPv2 of the ARM11 | bit for bit in every mode of FPSCR, short vectors too: [VFP.md](a32/emit/VFP.md). Underflow, inexact and small operands are not kept in the status |

| 64-bit code: Switch | |
|---|---|
| ARMv8.0 | integers, loads and stores, exclusives, branches, system registers: [a64/emit](a64/emit/README.md) |
| Floating point and Advanced SIMD | every form, bit for bit in every mode of FPCR: [FLOAT.md](a64/emit/FLOAT.md), [simd](a64/emit/simd/README.md) |
| Extensions | `crc32`, AES, SHA-1, SHA-2, `pmull`; from ARMv8.1 the atomics, from ARMv8.3 `ldapr` |

| Finding code | |
|---|---|
| 32-bit | jump tables of ARM's, Metrowerks' and GNU compilers and of people, far branches, veneers, functions that return twice, functions that only a pointer names: [a32/analyse](a32/analyse/README.md) |
| 64-bit | unwind tables with landing pads, jump tables of clang and GCC, stubs of imports, functions that nothing calls: [a64/analyse](a64/analyse/README.md) |

Not there, for anybody:

- 32-bit titles of the Switch (`v8a32`).
- Code that a program writes, decrypts or loads from somewhere while it runs. The recompiler sees what is in the file. Whoever has another way to run such code gives it at `A32Host::find` and `A64Host::find`, which are asked for every address that is called through a register.
- Big-endian data accesses (`setend be`).

## What does not nest

A guest call is a C++ call, and most of a program never notices. These things do not return the way they went:

| The guest | 32-bit | 64-bit |
|---|---|---|
| jumps to another function instead of calling it | it takes the place of the one that jumped | the same |
| throws frames of its callers away | the waiting calls are compared with the return address and the stack pointer; the ones that are over return | does not occur in compiled code; `check_returns` stops there |
| `longjmp` | goes on at a landing. `landings = "auto"` finds the place behind a `setjmp` that is called by its address | goes on at a resume point, by a C++ exception of the host |
| throws a C++ exception | the landing pads need `landing_points` | the landing pads come from the unwind tables |
| switches threads by itself | on a fiber for each (`other_stack`), or on one host stack with `landings = "all"` | not possible: put a host function that changes fibers in its place (`A64Code::set`) |
| is interrupted | in `poll`, at a safe point: `a32_run` inside it, `a32_exception_return` behind it | threads are host threads |

[run/a32](run/a32/README.md) and [run/a64](run/a64/README.md) have the whole of it, with examples for a console's bridge. When a place is missing the guest stops, and the text says which option names it.

## Speed

Start without the options of this section, get the title to run, then switch them on. Only `calls_change` can change a result (2.); without all of them it is easier to follow what a debugger shows.

1. **`registers_as_locals = true`** loads the registers that a function uses most into local variables, where the compiler can keep them in registers of its own, and stores them before everything that somebody
   else may look at. For 64-bit code add **`vectors_as_locals = true`**. What this does to the text, and who sees what when: [tool/locals](tool/locals/README.md).
2. **`calls_change = "convention"`** when the program is a compiler's work throughout. Registers that a callee has to keep then stay where they are over a call. Assembly that hands results back in other
   registers or in flags breaks it: games of the Game Boy Advance and the Nintendo DS have such code, in sound mixers above all.
3. **More registers are not better.** The host has fewer than the guest, and each function pays to load and store what it keeps. Six general and eight vector registers were the best numbers for two large
   titles of the Switch on x64 (below). A host with an ARM processor has more registers; which numbers are best there nobody has measured.
4. **`safe_points`**: `"blocks"` costs an addition and a comparison for each block, `"loops"` only in loops. Take `"blocks"` for the consoles whose games count cycles.
5. **`memory = "flat"`** saves the look at the page table for each access. Programs that talk to devices by address need pages.
6. `landings = "all"` and 64-bit resume points put labels in the middle of functions, which the compiler has to be ready for. Name the places instead when they are few.
7. `extents` makes the first call of each function compare its bytes. Only for overlays.

### Measured

Loops of a few instructions (`tests/legacy/arm/a32/locals/speed.cpp`, `a64/locals/speed.cpp`), 256 to 538 million instructions each, in seconds, without the options and with `true`. One run of the CI, on shared machines
with other tests beside it: a loop shows what is possible, and a tenth of a second is within what such machines vary.

| | Linux x64 | Windows x64 | Linux arm64 |
|---|---|---|---|
| 32-bit code, whole numbers, `pages` | 0.15, 0.13 | 0.35, 0.29 | 0.21, 0.16 |
| the same, `flat` | 0.15, 0.11 | 0.36, 0.17 | 0.21, 0.18 |
| the same, VFP, whose registers stay in the context | 0.18, 0.20 | 0.33, 0.31 | 0.16, 0.15 |
| 64-bit code, whole numbers | 0.15, 0.11 | 0.37, 0.15 | 0.11, 0.11 |
| the same, floats one by one | 0.22, 0.12 | 0.37, 0.19 | 0.18, 0.12 |
| the same, floats four at a time | 0.28, 0.10 | 0.45, 0.24 | 0.28, 0.34 |

A whole game gains far less, because it waits for memory and calls all the time. No title was measured with the recompiler here. What others wrote down for theirs, on x64 and with a recompiler of their own that keeps
registers in locals:

- [Revivedx/SavageWindRecomp](https://github.com/Revivedx/SavageWindRecomp) `d682522`: with the flags and the six most used general registers the main thread was busy 4 to 16 % less, and the library 14 % smaller.
  More than six were worse.
- [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd0`: with the eight most used vector registers 3.9 to 6.2 % less time in the guest. All 32 cost a fifth more instructions,
  because an x64 processor has 16.

## Tests

`test_tool_options.cpp`: every key, what is wrong with it and in which line. `test_tool.cpp`: the whole program: files and their time stamps, statistics, options that do not fit, damaged program folders.
`test_tool_locals.cpp`: what the pass writes, word by word, and what it refuses. `a32/locals` and `a64/locals`: the guests of the other folders once more with registers in local variables, 72 tests beside the 12 loops above: every
instruction, exclusive accesses under several threads, interrupts, overlays, `longjmp`, random functions beside an interpreter, and programs that clang compiled, also with
`calls_change = "convention"`; those with C++ exceptions run on Linux alone. The other tests are on the pages of their folders.

## The consoles

Each has the same parts, a module and an option each: `loader`, `bridge`, `system`, `gfx`, `audio`, `input`, `net`, and `title`, which puts them together for a port. The Switch has two
more: `maxwell`, the translator of its shaders, and `movie`, the SDK's film decoder. The parts of
Game Boy Advance, Nintendo DS and Nintendo 3DS know neither processor nor bridge: they implement interfaces of `include/nue_legacy/<console>/parts.hpp`, which the system module calls. Those
of the Switch have a core without a guest and, in `guest/`, a second library that joins it to the bridge.

`handheld` has the packed formats and the BIOS arithmetic that Game Boy Advance, Nintendo DS and Nintendo 3DS share, `tile2d` their 2D engine, `lcd` the way of their pictures to the screen.
What every console needs of the host exists once, in modules that name no console: `host_sound` (from a console's sound to NUE's mixer), `host_sockets`, `host_video` (the place for a
port's film decoder) and `spirv_kit` (SPIR-V writer and evaluator). They are declared by `src/legacy/ppc/consoles.cmake`; `consoles.cmake` here names them as needs.

## Adding to a console

Every module has a line in `consoles.cmake` and a folder; its author adds sources there and tests in `tests/legacy/<console>/<part>/` and touches nothing else.
`cmake/modules.cmake` begins with the rules.
