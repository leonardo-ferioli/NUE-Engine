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
code), and for whoever makes a port `trace.hpp` (what was interpreted) and `compare.hpp` (whether the translation does what the interpreter does). The consoles' side: `include/nue_legacy/gb/gb.hpp`, `gb/bridge/machine.hpp`.

| Folder | What | State |
|---|---|---|
| `runtime/` | run loop, interpreter, lookup; traces; the comparison | written; `nue_test_legacy_sm83_ops`, `_interpreter`, `_run`, `_trace`, `_trace_promise`, `_compare` |
| `isa/` | the instruction set for the tool, traces, the comparison and the assembler of the tests. A game that uses neither traces nor the comparison does not contain it | written; `nue_test_legacy_sm83_isa` |
| `config/` | the TOML file, the ROM, symbol files, traces | written; `nue_test_legacy_sm83_emit_config`, `_trace_config` |
| `analyse/` | which bytes are code, in which bank: a package of its own, with the contract in [analyse/analysis.hpp](analyse/analysis.hpp) | see the folder |
| `emit/` | the C++: below | written; `nue_test_legacy_sm83_emit_text`, `_emit_files`, `_guests`, `_single`, `_random`; code in memory: `_ram_text`, `_ram_guests`, `_ram_each`, `_ram_random` |
| `ci/` | the vectors of another project, fetched and run by the job `suites` | [ci/README.md](ci/README.md) |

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
| `<name>.ram.cpp` | the functions of code in memory, with the bytes that each needs to be there. Always written, and always to be compiled: a ROM has some without a word in the configuration (below) |
| `<name>.report.txt` | instructions by the way they were found, banks, tables, hooks, code in memory, and every place that is left to the run loop with the entry that would settle it |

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
| `ram`, `ram_pieces`, `ram_transfer`, `ram_function` | code in memory: the file, which instructions belong together, the routine of the transfer to object memory, the text of a function |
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

### Code in memory

Three sources: `[[ram_code]]` (these bytes of the ROM run at that address), the `ram` lines of traces, and the routine that starts a transfer to object memory, which is found in the ROM by its shape
([emit/ram_transfer.cpp](emit/ram_transfer.cpp)) and is right at any address.

- **A function runs only while its bytes are in memory.** The run loop compares them each time it enters one, and the function compares them again after a write that hit them; when they are not the same it leaves behind the write.
  Writes at addresses that are known before are compared then or not at all; work memory counts through its echo as well, and cartridge memory as if it filled its 8 KiB once or often.
- **An operand that changes** (`changes`, or `??` in a trace) is not compared, and is read when the instruction runs. An opcode that changes is other code: another version of the place.
- **Small pieces.** What jumps to each other is one function; the routine behind it is another, so that one that is overwritten does not take its neighbours along. Data between them are not compared.
- **A piece ends where other memory begins**: at A000, C000, D000, E000, F000 and FE00. An instruction that lies across such an address is left to the interpreter, and the report names it.
- **The transfer routine is there once for each of its instructions**, as a piece from that one to the end: the write that starts the transfer makes the loop look at the time, so it is always left in the middle.

### Run, trace, translate again

```
Trace trace;                                    [main]
trace.watch(context);                           traces = ["one.trace", "two.trace"]
... play ...
save(trace.write());  puts(trace.report(context).c_str());
```

The text is described in [trace.hpp](../../../include/nue_legacy/sm83/trace.hpp). A line `ram` is a promise: whenever one of its instructions was interpreted, all of its bytes were in memory but for the ones marked `??`. So one
trace settles everything that was met in the run it comes from; what other runs meet comes with their traces, and the tool puts several together. An address at which more than four opcodes were met is code that the program
writes as it goes (`ram C123 *`): it stays with the interpreter on purpose, and what stands around it is translated.

`BB:AAAA` is written by other recompilers too. gb-recompiled reads and writes the bank in decimal numbers: from bank 10 on its files mean other places here.

`compare()` ([compare.hpp](../../../include/nue_legacy/sm83/compare.hpp)) runs a translated and an interpreted machine side by side, frame by frame, and names the first instruction that leaves something else behind: bank, address,
text, and which register or byte. It needs two functions of the port, one that makes a machine and one that gives it the buttons of a frame. It looks at the registers, at the memory from 8000 up as the program could read it, and
at what the machine wants to add. When the difference is there only while code runs in one piece it says so and gives the time, and it tells a machine that is not the same twice from a wrong translation.

### Coverage

| Group | Implemented | Accepted, without effect | Missing |
|---|---|---|---|
| instructions | all 500, HALT and STOP among them (what STOP does is the console's) | | |
| the eleven opcodes that do not exist | | | not translated: the interpreter stops the processor there, as the console does |
| banks | every bank in both windows, up to 512; both views in one file | | |
| `[[hook]]`, names, symbol files | all | | |
| code in memory | `[[ram_code]]`, traces, the transfer routine | | instructions across a border of two memories and code that is made while the program runs: the interpreter has them |
| traces | places of the ROM, code in memory, counts of instructions and of time | places in memory without their bytes, as other tools write them | |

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
| `ram_guests` | six programs that run code in memory, **translated twice, the second time with the trace of the first translation** (made while the tests are built): operands and jump targets that change, code that writes over itself ahead, behind, with the stack and through the echo, code over D000 and in cartridge memory, places of the ROM that no analysis can know. In the second translation nothing is interpreted, wherever it is cut; in the one that makes its code anew every time, that one instruction is. The transfer routine at every address of high memory, entered at each instruction | registers from the model below; everything else from the interpreter |
| `ram_each` | every instruction but HALT and STOP as code in memory, 64 states each, with operands that change every time and with fixed ones; and that a block is taken only while its bytes are there | the interpreter |
| `ram_random` | forty programs made by chance that are rewritten all the time by themselves and by the ROM, translated from one trace: nothing is left to the interpreter that a translation could have | the interpreter |
| `ram_text` | which instructions a block has, where it is cut, the shapes of the transfer routine and what only looks like it, when a function compares its bytes, the table, the report | counted by hand |
| `trace` | the traces of small programs, line by line; counts; written, read and written again; what is no trace | by hand from the sources; the times from the model |
| `trace_promise` | the promise above, for programs made by chance and without a compiler: at every instruction of a second run some line of the trace fits | the bytes in memory at that moment |
| `trace_config` | traces in the configuration | by hand |
| `compare` | agreement; a wrong result, time and byte in functions written by hand, each named with its place; a mistake that needs code in one piece; machines that are not the same from the start, or not the same twice | the mistakes were put there |
| `vectors` | 498,000 cases of SingleStepTests/sm83 through the interpreter, with the bus of every machine cycle; skipped where the files are not ([ci](ci/README.md)) | another emulator's processor |
| `missing_rom`, `wrong_rom`, `bad_entry`, `bad_bank_says_where`, `bad_hook_says_where`, `bad_key`, and `..._fails` | what the tool refuses, its message and its exit code | |

The configurations of these cartridges name every place that a plain walk from 0100 does not reach. As long as `analyse/` is only a contract they are translated by `nue_sm83_walk`, the same tool with that walk in the place of the
analysis (`tests/legacy/sm83/emit_walk.cpp`); `guests.cmake` goes over to `nue_sm83_recomp` by itself when the analysis is there.

What of the nineteen programs is still interpreted, and why: the code that one of them copies to memory and changes, since nobody gives the tool a trace of it (8 instructions; `ram_guests` does that with programs of its own), the
instruction with its last byte in the other window (1), and the ones behind a HALT that does not sleep, whose first byte the processor reads twice (2). The others run without the interpreter.

**Where the numbers come from.** A model of the processor in Python, written from the documentation for the research of this module, agrees with the 500,000 vectors of SingleStepTests/sm83 (MIT) in registers,
memory and the bus access of every machine cycle. `tests/legacy/sm83/golden.hpp` has hashes of that model for every operation and every opcode; `guests.hpp` has nineteen small programs with their results. Nothing in them comes from this
code.

**Limits.** HALT wakes up in whole machine cycles. The vectors say nothing about double speed, STOP, or what a transfer to object memory does to the bus: those belong to the consoles' modules and their tests.

## Origin

Traces, code in memory and the comparison are NUE's own. That traces carry the bytes of code in memory with the operands that varied, four versions of an address at most, and that the transfer routine is recognised in the ROM and
translated for any address is the design of gbkit as its documents describe it; the shapes of the routine are from [Pan Docs](https://github.com/gbdev/pandocs) `728441a` (OAM DMA Transfer, CC0). No code was taken. The vectors are
[SingleStepTests/sm83](https://github.com/SingleStepTests/sm83) `f9c3021` (MIT), fetched by CI and never stored.

The emitter is NUE's own. Its design was compared with those of [gbkit](https://github.com/vs-sr-dev/gbkit) `1bdfdc9`, [retrorecomp](https://github.com/Xalcker/retrorecomp) `83259f0` and
[gb-recompiled](https://github.com/arcanite24/gb-recompiled) `9150f87` (MIT all three); the limits of 32 bytes and 1,500 instructions are retrorecomp's numbers, and no code of theirs is here. The TOML reader is toml++ (MIT), from
`src/legacy/mips/third_party/tomlplusplus`. The register of the family is [docs/THIRD_PARTY_SM83.md](../../../docs/THIRD_PARTY_SM83.md).
