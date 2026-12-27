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
| `tool/` | the program `nue_arm_recomp`: options, files, messages |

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

## Options of `nue_arm_recomp`

`nue_arm_recomp options.toml`; paths count from the file. An unknown key is an error. The tool ends with an error when something was not translated, and names each.

| Key | Meaning |
|---|---|
| `program`, `out` | the folder that the console's loader wrote; the folder for the C++ |
| `files` | into how many files the code is cut, by address |
| `entries`, `entries_file` | functions that nothing points to; the same from a file with one hexadecimal number per line (what a run missed) |
| `[[function]] address, size` | a size that the analysis gets wrong |
| `[[switch]] at, targets` | a jump table that it does not find |
| `[[data]] address, size` | data between code |
| `no_return`, `landing_points` | functions that never come back; places in the middle of a function where the guest does |
| `landings` | `none`, `auto`, `all`: which return points are entries of the table |
| `safe_points` | `none`, `loops`, `blocks`: where 32-bit code lets time pass |
| `[cycles]` | the costs that `blocks` adds up, by name |
| `memory` | `flat` or `pages`; ARMv6 is flat by itself |
| `extents` | the bytes and checksum of each function, for code that others take the place of |
| `check_returns` | 64-bit code: stops at a callee that did not come back |
| `registers_as_locals`, `vectors_as_locals` | speed |
| `comments`, `allow_problems` | the instruction beside its code; what was not translated stops at run time instead of failing the tool |

Compile the code with clang and `-fno-strict-aliasing -ffp-contract=off`.

## What is there

First version: a guest of each kind goes from its program folder through the recompiler and runs (`tests/legacy/arm/a32/first`, `a64/first`).

| | Done | Not yet |
|---|---|---|
| 32-bit | ARMv4T, ARMv5TE without its 16-bit multiplications; ARM and Thumb | ARMv6, VFP; jump tables beyond the ones given; flags that nobody reads are still stored; landings |
| 64-bit | integers, loads and stores of general registers, branches, system registers | exclusives, floating point, Advanced SIMD; functions from unwind tables; jump tables; resume points |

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
