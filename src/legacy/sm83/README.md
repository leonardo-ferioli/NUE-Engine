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
| `config/` | the TOML file, the ROM, symbol files | written, but for traces |
| `analyse/` | which bytes are code, in which bank | the contract; not written yet |
| `emit/` | the C++ ([emit/emit.hpp](emit/emit.hpp) has what each instruction becomes) | the contract; not written yet |

**Where the numbers of the tests come from.** A model of the processor in Python, written from the documentation for the research of this module, agrees with the 500,000 vectors of SingleStepTests/sm83 (MIT) in registers,
memory and the bus access of every machine cycle. `tests/legacy/sm83/golden.hpp` has hashes of that model for every operation and every opcode; `guests.hpp` has nineteen small programs with their results. Nothing in them comes from this
code.

**Limits.** HALT wakes up in whole machine cycles. The vectors say nothing about double speed, STOP, or what a transfer to object memory does to the bus: those belong to the consoles' modules and their tests.
