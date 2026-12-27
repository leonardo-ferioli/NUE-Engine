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
| `recomp/` | the translator: `unit.hpp` one program on its way, `emitter.hpp` the writer of a function, a file per group of instructions, `flat.cpp`, `relocatable.cpp`, `settle.cpp`, `output.cpp` |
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
| moments when the bridge wants to be called | `ctx.downcount` before backward branches and before jumps through CTR (`poll_loops`): every loop of the guest passes one. `ctx.attention` at function entries (`enter_hook`; other threads may set it, atomically) |
| going back to where `setjmp` or `OSSaveContext` was called | `save_context`, `restore_context`, and `ppc_resume()` for a bridge that replaces them: `resume.h` |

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

Every key is a field of `Options` in `recomp/unit.hpp`, with what it does. The generated files need clang, `-fno-strict-aliasing -ffp-contract=off`.

What the analysis cannot find is said in tables of their own:

```toml
[[function]]
address = 0x80003400
size = 0x40                    # taken as given
flat = true                    # LR and CTR lead to places inside: see below. flat_functions in [main] says the same
entries = [0x80003410]         # places inside a flat function that a pointer leads to. Direct branches there are found without help

[[switch]]
at = 0x80003204                # a bctr
reg = 3                        # the register with the index; without it, the address in CTR is looked up among the labels
labels = [0x80003208, 0x80003210]
```

`restgpr_14`, `savegpr_14` and the other four are the first label of a compiler's helper that saves or restores registers; each of its labels becomes a function
that runs on into the next.

The tool ends with 1 when something cannot be translated faithfully, after a report that counts the problems of each kind and shows some of them. With
`allow_unresolved = true` it ends with 0, and the code stops (`PPCStop`) when it gets to such a place. What nothing leads to, such as padding or data between two
functions, is no problem.

## How branches are translated

| In the guest | In C++ |
|---|---|
| a branch inside the function | `goto loc_X;` |
| a branch to another function, `bctr` | a tail call that the compiler guarantees (`PPC_TAIL_CALL_FUNC`, `PPC_TAIL_CALL_INDIRECT_FUNC`): the host's stack does not grow |
| `bl` | `ctx.lr = next; PPC_CALL_FUNC(name);`, or through the table. `bl .+4` only writes LR |
| `blr` | `return;`, without a look at LR: compilers use it for nothing else |
| a conditional form | the same inside `if (...)`. CTR counts in the condition, on 64 bits on the Cell and 32 on the others; LR is written whether the branch is taken or not |
| `bcctr` that counts CTR | a problem: an invalid form |
| `bctr` with a jump table | `switch` |

**Flat functions** (`recomp/flat.cpp`) are for the rest: hand-written code, landing pads, a `bctr` nobody resolved. In them a call to an address inside is a jump,
and `blr` and `bctr` go to a `switch` over the places LR and CTR can hold: the address after each branch, branch targets, what the code makes with `lis` and
`addi` or from `bl .+4`. LR as it was at the start is the return; any other address goes on in the function that is there, or stops. A flat function can be entered at
its `entries`, which have slots in the table. The analysis marks some, the configuration others, and a direct branch into the middle of a function makes that one flat.

**Calls that return twice** (`include/nue_legacy/ppc/resume.h`). Around a call of a function in `save_context` the generated code keeps a copy of the context and a
place of the host's stack, under the guest address in r3. A function in `restore_context` that is translated becomes the jump there (`longjmp`); one in
`host_functions` is the bridge's, which switches fibers if it has to and calls `ppc_resume`. A function that only jumps to one of `save_context` counts as one.

**Relocatable programs** (`relocatable = true` in `program.txt`: REL). The tool gives section n the addresses from `(n + 1) << 24`, links the image there for the
analysis, and names functions and reads the configuration by these numbers. The generated code knows only `<name>_bases[section] + offset`: the bridge writes the bases
(`PPCModule::section_bases`) when the game has linked the module, and then registers it with `ppc_add_module`. Branches to the program go through the table. Where only
the game's linker knows a target (`kPpcLinked`: a module that calls another one) the code reads the instruction that the linker completed, in guest memory.

### What the text of a function looks like

For passes (`passes/`) and for whoever reads it: labels are `loc_<address>:` at the start of a line, a statement of the recompiler begins with one tab. Every register is
named `ctx.<register>`. `return;`, the two tail calls and `PPC_STOP` are the only ways out of an ordinary function. In a function with `Function::flat` or
`Function::saves` (it holds `PPC_SAVE_CALL`, and `PPC_LEAVE_SAVES();` before each way out) every register has to stay in the context.

## Files written

`ppc_config.h`, `<name>.<n>.cpp`, `<name>.module.cpp` and `<name>.h`. Functions go to a file by their address, and the cuts depend on the size of the code only. A code file
declares just the functions it names and does not include `<name>.h`, so one function more or less rebuilds one code file and the module. Files whose text would not
change are left alone; code files of an earlier run with a larger `files` are removed.

## State

By tests that ran in CI on Linux x64, Linux ARM64 and Windows x64; for Android ARM64 the run time compiles, and nothing ran there. Control flow: every form of `bc`, `bclr`, `bcctr` with and without link on both kinds of processor, jump tables from the configuration, tail calls, helpers
entered in the middle, flat functions with entries, `setjmp` and `longjmp`, a thread switch over fibers, a module without addresses at two places in turn, waiting for
another host thread, refusals and stops, the files written. From before: the decoder for the four processors, program folders, the function table, both calling
conventions, the guest's printf, fibers, a first guest for both kinds of processor, and a guest of two programs.

What the groups of instructions cover is said by the tests of each: `tests/legacy/ppc/<group>/`. A group that returns false for an instruction makes it a problem.

Written, and not covered by a test:

- the helpers for floating-point and vector registers (`savefpr_14`, `savevr_20` and their like): the same code as the one for general registers, which is tested;
- a relocatable program for the Cell, and a conditional branch that only the game's linker completes (the function that reads its word is tested, the generated code is not);
- a call of a `save_context` function inside a flat function;
- the time and the memory the tool takes for a program of millions of instructions.

The test of `ordered_memory` runs on ARM64, where it matters, but a missing barrier need not show in it: it proves that the wait ends, and makes a wrong order unlikely.

Missing:

- **C++ exceptions of the guest.** An unwinder of the game restores registers from stack frames and jumps to a landing pad in the middle of a function whose host frame is
  further up. A flat function can be entered there, but the host frames in between stay.
- **Code made at run time**: an address without a function stops with its number.

## Differences from the console

- `bcl`, `bclrl` and `bcctrl` write LR also when the branch is not taken. QEMU and RPCS3 do the same; Dolphin, decaf and pureikyubu write it only when the branch is
  taken. Nobody here has measured it on a console. Compilers make no such call whose LR is read afterwards.
- `blr` in a function that is not flat returns to the caller even when LR was changed. Name such a function in `flat_functions`.
- A tail call to a function of `save_context` is refused, except from a function that does nothing else: the frame it would come back to is gone.
- After `ppc_resume` the registers are those of the call that saved, also when the guest has changed its own copy of them in memory (`ppc_saved_context` is there for
  a bridge whose guest does).
- A reservation (`lwarx`, `stwcx.`) is a compare and swap of the bytes that were read, unless the bridge replaces `store_conditional`.
- The status bits of FPSCR are kept as written and never set by an operation; the rounding mode is real.

## Tests

`tests/legacy/ppc`. A guest is written by the test itself with `guest_asm.hpp`, on the recompiler's own table; `guests.cmake` has the tests that run recompiled code.
