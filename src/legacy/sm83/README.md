# The Game Boy and the Game Boy Color

Step 9 of [docs/ROADMAP.md](../../../docs/ROADMAP.md), with the [SuperH consoles](../sh/README.md). This folder is what the two consoles share: a static recompiler for their processor, `nue_sm83_recomp`, and
`nue_legacy_sm83`, the library with the run loop and the interpreter that its output needs. The consoles are sets of modules in `src/legacy/gb/` and `src/legacy/gbc/`.

```
 the game's cartridge image  ->  nue_sm83_recomp  ->  <name>.bank_000.cpp ... <name>.program.cpp      (+ a TOML file, a symbol file, traces of runs)
                                                                    |
                                                                    v
    gb/loader -> gb::Machine (bridge)  <->  sm83::run: translated code where there is some, the interpreter where there is none
                        |
        system (mapper, timer, transfers), picture, sound, buttons, link: devices that catch up when they are touched
```

## Modules

Every module is OFF by default, has its own option, library and tests, and brings only what it depends on ([consoles.cmake](consoles.cmake)). `NUE_WITH_LEGACY_GB` and `NUE_WITH_LEGACY_GBC` turn on a whole console.

| Module | Folder | Depends on |
|---|---|---|
| `sm83` | `src/legacy/sm83` | nothing |
| `gb_loader gb_bridge gb_system gb_gfx gb_audio gb_input gb_net` | `src/legacy/gb/<part>` | `machine` (guest time, devices) and what each needs outside of the console |
| `gbc_loader` ... `gbc_net` | `src/legacy/gbc/<part>` | the module of the same name of the original. The Color is the same machine with more registers: nothing of the original asks whether it is on one |

## Decisions

- **The interpreter is part of the run time.** Nearly every game copies a routine to high memory and runs it once in a frame, some write code while they run, and no analysis finds every instruction of a ROM. What is
  translated runs translated; the rest is interpreted, counted, and can be given to the tool as a trace. A game is right from the first day and gets faster.
- **One statement of what an instruction does.** Operations are inline functions (`ops.hpp`); the interpreter and generated code only choose which one to call and how the operand arrives.
- **Every transfer goes back to one loop.** There is no calling convention on this processor and the stack is data, so a CALL pushes its address on the guest's stack and leaves; the loop finds what is next by bank and
  address, two loads. Generated code can be entered at any instruction and looks at the time before each: interrupts arrive between the right two instructions, and a run can be cut at any tick.
- **A location is a bank, a window and an address.** Banks change under the program; the mapper re-points the pages and calls `attention()`, and the running code comes back before its next instruction. No check
  after writes is needed in generated code.
- **Time in ticks of 2^23 Hz.** A dot of the picture is always 2, whatever the speed of the processor. Devices never ask.
- **No boot ROM and no logo.** Programs start at 0100 with the registers that the boot ROM leaves.

## The contract

Headers in `include/nue_legacy/sm83/`: `context.hpp` (registers, time, `Bus`), `ops.hpp`, `run.hpp` (the loop, one instruction), `program.hpp` (what the tool writes), `recomp.h` (the words and the shape of generated
code). The consoles' side: `include/nue_legacy/gb/gb.hpp`, `gb/bridge/machine.hpp`.

| Folder | What | State |
|---|---|---|
| `runtime/` | run loop, interpreter, lookup | written; `nue_test_legacy_sm83_ops`, `_interpreter`, `_run` |
| `isa/` | the instruction set for the tool and the assembler of the tests | written; `nue_test_legacy_sm83_isa` |
| `config/` | the TOML file, the ROM, symbol files | written, but for traces; `nue_test_legacy_sm83_emit_config` |
| `analyse/` | which bytes are code, in which bank: a package of its own, with the contract in [analyse/analysis.hpp](analyse/analysis.hpp) | see the folder |
| `emit/` | the C++: below | written, but for code in memory; `nue_test_legacy_sm83_emit_text`, `_emit_files`, `_guests`, `_single`, `_random` |

## The tool

`nue_sm83_recomp <config.toml>`; every key is described in [config/config.hpp](config/config.hpp). It fails, with a message, when the ROM is missing or is not the one of `rom_hash`, when the file has a key that nobody knows or a
number that cannot be right, and when an entry, a table or a hook of the configuration has no code (all of them are listed; `allow_unresolved` makes warnings of them). A `JP HL` or a call into a bank that nobody can know is
no error: the run loop finds the place, and the report says what to write into the configuration.

### What comes out

| File | What |
|---|---|
| `<name>.h` | `extern const Program <prefix>program`, every function, the hooks that the port has to define, and `<prefix>names`: the names of the configuration and of the symbol file, each a reference to the function that has the place |
| `<name>.bank_NNN.cpp` | the functions of one bank (three decimal digits), in both windows if it is seen in both |
| `<name>.program.cpp` | the tables: for each bank as each window shows it, pages of 256 addresses with the number of the function that can be entered there. Only pages with code are written: 512 bytes each |
| `<name>.ram.cpp` | code in memory; without functions until `[[ram_code]]` is translated |
| `<name>.report.txt` | instructions by the way they were found, banks, tables, hooks, and every place that is left to the run loop with the entry that would settle it |

A file whose text is the same is left alone, so the compiler sees only what changed. Files of banks that have no code any more are taken away, if the tool wrote them.

A function is a run of instructions of one bank in one window: `sm83_b005_4A20`, or `sm83_w005_0150` for another bank than 0 at 0000. It ends where more than 32 bytes have no code, after 1,500 instructions, and
before a place with a hook. It is not a routine of the program: it can have many, and any of its instructions is an entrance. It is entered at `c.pc`.

`Program::rom` is the size and the hash of the image filled up with FF to a power of two, as `gb/loader` hands it to the console. For a file that is complete that is the hash of the file; `rom_hash` in the configuration takes
either.

### How it is written

| Files of `emit/` | What |
|---|---|
| `emit.hpp`, `instruction` | the statements of each of the 500 instructions, with the machine cycle of every access |
| `function` | which instructions a function has; labels, the switch that enters it, and where control goes on |
| `tables` | the header and the tables |
| `output`, `output_report`, `files` | the files, the report, what is on disk already |
| `emit_text` | small words |

- **Two labels for each instruction.** `L_` looks at the time and is where control inside the function arrives; `E_` does not look and is where the switch enters. So a call always runs an instruction, exactly one when the time
  is over, and interrupts, a change of bank or the end of a frame come between the right two.
- **The bytes of an instruction are not read again.** Their time passes at its beginning, in one piece, and every other access is at its own machine cycle. A device cannot tell the difference: all code that is translated is
  in ROM, and reading ROM has no effect.
- **Instructions that overlap** are both written, in the order of their addresses; where the next one in that order is not the one that control goes on at, a `goto` follows.
- **An instruction that crosses the end of a window** (its operand is in the other one, where any bank can be) is in no table: the interpreter runs it.
- **A hook** runs whenever control arrives at its place, also from inside of the function around it. What it replaces keeps its name and can be called from the hook: `c.pc` is right for it already. A hook that does the work by
  itself leaves `c.pc`, `c.sp` and the time as the routine would: `c.pc = ops::pop(c)` is a RET.
- **Operands are constants.** A port that patches the ROM while the program runs changes the data that it reads and not the instructions.

### Coverage

| Group | Implemented | Accepted, without effect | Missing |
|---|---|---|---|
| instructions | all 500, HALT and STOP among them (what STOP does is the console's) | | |
| the eleven opcodes that do not exist | | | not translated: the interpreter stops the processor there, as the console does |
| banks | every bank in both windows, up to 512; both views in one file | | |
| `[[hook]]`, names, symbol files | all | | |
| `[[ram_code]]` | | | not translated yet: the tool says so, and the interpreter runs that code. The run time has what it needs (`RamBlock`, `ram_same`) |
| `traces` | | | a configuration that names one is refused: package `sm83-traces` |

## Tests

Cartridges are text in C++ (`tests/legacy/sm83/asm/assembler.hpp`), made while the tests are built and sent through the whole path by `nue_sm83_guest()` ([cmake/NueSm83Guest.cmake](cmake/NueSm83Guest.cmake)).

| Test | Checks | Where the expected results come from |
|---|---|---|
| `ops`, `interpreter`, `isa` | every operation with every input, every opcode with its bus, lengths and cycles | hashes of the model below; `isa` from tables written another way |
| `run` | the loop, by interpretation: nineteen small programs, cut anywhere, sleep, two machines | the model |
| `guests` | the same nineteen programs **translated**: registers, memory, time, every access that is not the reading of an instruction in its machine cycle, with memory through functions and through pages; cut anywhere, also after every machine cycle; at double speed; hooks at a routine and in the middle of a loop; one bank in both windows | the model; for the accesses the interpreter's list, whose hash is the model's |
| `single` | every instruction but HALT and STOP, translated, four operands each, 64 states each: registers, interrupts, time, accesses, whether it asks the loop to look | the interpreter |
| `random` | some 7,000 instructions by chance in three banks, with interrupts at times by chance, from 24 states; cut anywhere | the interpreter |
| `emit_text` | the time of the 500 texts; labels, overlaps, where functions are cut, hooks, names | the table of the instruction set; the text itself |
| `emit_files` | the tables address by address, names, the report, files that are left alone or taken away | counted by hand |
| `emit_config` | every key, and every way in which the file can be wrong | worked out by hand |
| `missing_rom`, `wrong_rom`, `bad_entry`, `bad_bank_says_where`, `bad_hook_says_where`, `bad_key`, and `..._fails` | what the tool refuses, its message and its exit code | |

The configurations of these cartridges name every place that a plain walk from 0100 does not reach. As long as `analyse/` is only a contract they are translated by `nue_sm83_walk`, the same tool with that walk in the place of the
analysis (`tests/legacy/sm83/emit_walk.cpp`); `guests.cmake` goes over to `nue_sm83_recomp` by itself when the analysis is there.

What of the nineteen programs is still interpreted, and why: the code that two of them copy to memory (8 and 84 instructions), the instruction with its last byte in the other window (1), and the ones behind a HALT that does not sleep, whose first
byte the processor reads twice (2). The others run without the interpreter.

**Where the numbers come from.** A model of the processor in Python, written from the documentation for the research of this module, agrees with the 500,000 vectors of SingleStepTests/sm83 (MIT) in registers,
memory and the bus access of every machine cycle. `tests/legacy/sm83/golden.hpp` has hashes of that model for every operation and every opcode; `guests.hpp` has nineteen small programs with their results. Nothing in them comes from this
code.

**Limits.** HALT wakes up in whole machine cycles. The vectors say nothing about double speed, STOP, or what a transfer to object memory does to the bus: those belong to the consoles' modules and their tests.

## Origin

The emitter is NUE's own. Its design was compared with those of [gbkit](https://github.com/vs-sr-dev/gbkit) `1bdfdc9`, [retrorecomp](https://github.com/Xalcker/retrorecomp) `83259f0` and
[gb-recompiled](https://github.com/arcanite24/gb-recompiled) `9150f87` (MIT all three); the limits of 32 bytes and 1,500 instructions are retrorecomp's numbers, and no code of theirs is here. The TOML reader is toml++ (MIT), from
`src/legacy/mips/third_party/tomlplusplus`. The register of the family is [docs/THIRD_PARTY_SM83.md](../../../docs/THIRD_PARTY_SM83.md).
