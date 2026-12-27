# `legacy_ppc`: the PowerPC family

What PlayStation 3 (Cell), Wii U (Espresso), Wii (Broadway) and GameCube (Gekko) share: one static recompiler, and what its code needs to run. Option
`NUE_WITH_LEGACY_PPC`. Origin and licences: [THIRD_PARTY_PPC.md](../../../docs/THIRD_PARTY_PPC.md).

```
 game file -> the console's loader tool -> program folder -> nue_ppc_recomp -> C++ -> the port, with the console's bridge
              src/legacy/<console>/loader    program.txt       config.toml           nue::legacy_ppc, nue::legacy_<console>_bridge
                                             image.bin
```

| Folder | What it is |
|---|---|
| `isa/` | the instructions as data (`ops.inc`, written by `gen_isa.py`), the decoder, the processors (`Profile`) |
| `recomp/` | the translator: `unit.hpp` one program on its way, `emitter.hpp` the writer of a function, a file per group of instructions |
| `analyse/` | where functions begin and end, jump tables |
| `passes/` | better text from the text of a function |
| `tool/` | `nue_ppc_recomp` |
| `runtime/`, `include/nue_legacy/ppc/` | what the generated code and the bridges use |
| `cmake/modules.cmake`, `consoles.cmake` | how every module of the four consoles is declared, built and tested |

## The contract

A recompiled function is `void game_80003100(PPCContext& ctx, uint8_t* base)`. It reads and writes `ctx` and guest memory at `base + address`, and nothing else. It
names no console, so a console's libraries are compiled once, apart from any game. What leaves the guest:

| What | How |
|---|---|
| a call the recompiler can name | a call of the C++ function |
| any other call: a pointer, an import, a function the port replaces (`host_functions`) | `ctx.functions`, a table from guest addresses to host functions, in as many ranges as there are. An address without a function stops with its number |
| `sc`, special registers, the time base, `rfi`, traps, memory at or above `slow_above` | `ctx.hooks`, function pointers that the bridge fills |
| moments when the bridge wants to be called | `ctx.downcount` at backward branches (`poll_loops`), `ctx.attention` at function entries (`enter_hook`; other threads may set it, atomically) |

An import is an address: what the program calls (a slot or a stub). The bridge puts the host's function there, made from its C++ signature: `adapt750<&f>`
(`abi_750.hpp`: GameCube, Wii, Wii U) or `adapt_cell<&f>` (`abi_cell.hpp`: PlayStation 3). The other way, `call750<R>(ctx, base, address, ...)` and
`call_cell<R>(ctx, base, descriptor, ...)`. The guest's printf, for host functions that take a format: `format_guest()` in `format.hpp`.

A loader describes its file as a `Program` (`program.hpp`): sections, places where functions begin, imports, branches whose target only a relocation tells. The
recompiler knows no container format.

## Configuration

`nue_ppc_recomp config.toml`. Paths are relative to the file; an unknown key is an error.

```toml
[main]
program = "program"            # the folder the console's loader tool wrote
out = "ppc"
files = 16                     # <name>.0.cpp ... <name>.15.cpp, cut by address
slow_above = 0xC0000000        # what the console's bridge asks for: its README says which of these
gather_pipe = 0xCC008000
poll_loops = true
```

Every key is a field of `Options` in `recomp/unit.hpp`, with what it does. `[[function]] address, size` and `[[switch]] at, reg, labels` say what the analysis cannot
find. The generated files need clang, `-fno-strict-aliasing -ffp-contract=off`.

## State

Works, by tests that ran in CI on Linux and Windows: the decoder for the four processors, program folders, the function table, both calling conventions, the guest's
printf, fibers, a first guest (a loop, direct and indirect calls, a call to an import, a system call) recompiled and run for both kinds of processor, and a guest of two
programs that call each other.

Not there yet: most instructions. The groups that return false in `recomp/*.cpp` are the list.

## Differences from the console

- A reservation (`lwarx`, `stwcx.`) is a compare and swap of the bytes that were read, unless the bridge replaces `store_conditional`.
- The status bits of FPSCR are kept as written and never set by an operation; the rounding mode is real.

## Tests

`tests/legacy/ppc`. A guest is written by the test itself with `guest_asm.hpp`, on the recompiler's own table; `guests.cmake` has the tests that run recompiled code.
