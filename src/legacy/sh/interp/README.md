# legacy_sh: interpreter

`sh::interp::Interpreter` ([interpreter.hpp](../../../../include/nue_legacy/sh/interp/interpreter.hpp)): the instructions of both processors, one at a time from guest memory. It is the reference that the recompiler's output is compared
with, and it can run code that nobody saw when the program was translated, if a port asks for it ([fall_back.hpp](../../../../include/nue_legacy/sh/interp/fall_back.hpp)). By default a program stops at such code, with its address.

Module `nue_legacy_sh_interp`, option `NUE_WITH_LEGACY_SH_INTERP`, tests `nue_test_legacy_sh_interp_*`. Depends on `sh` alone.

| File | What |
|---|---|
| `interpreter.cpp` | one instruction: read, decoded (a table of all 65,536 words, 768 KiB for a processor, made when its first instruction runs), paid, run; `Interpreter::run` |
| `integer.cpp`, `memory.cpp`, `system.cpp`, `fpu.cpp` | the groups, in the rows and the order of the emitter's |
| `control.cpp` | jumps, calls, returns and their slots, `trapa`, `sleep` |
| `fall_back.cpp` | untranslated code in a translated program |

## Covered

| | |
|---|---|
| Implemented | all 142 rows of the SH-2 and all 209 of the SH-4, with FPSCR.PR, SZ, FR, RM and DN as they are when the instruction runs. A jump and its slot are one step. On the SH-2 a literal in a slot is counted from where the jump goes. `rte`, `trapa`, `sleep`, `pref` to a store queue and the cache instructions go through `Host`, as in generated code. A write of SR asks the host at once, one in a slot and `rte` make the next checkpoint come at once. Time as generated code counts it (`emit/flow_cost.hpp`). `run` until an address, until the processor is parked, or until a callback wants the address |
| Accepted, without effect | what generated code accepts: `ldtlb`, the enable bits of FPSCR, `pref` elsewhere |
| Stops the program | a word that is no instruction of the processor, a jump, a trap or (SH-4) something relative to the program counter in a slot, an odd address: `machine::fatal`, with the address and PR |
| Missing | the exceptions of the processor for the same things, address errors |

What an instruction does is in `nue_legacy/sh/ops`, for generated code and for this. So the two cannot disagree about a sum; what they can disagree about is which operation, which registers, which address, in which order and at what time,
and that is what comparing them finds. What the operations themselves do is compared with models that do not use them (below).

### Where it differs from generated code

- **The host is asked for the time before any instruction**, not only at labels. An interrupt can come anywhere but between a jump and its slot, as on the processor.
- **ctx.cycles is up to date at every instruction**, also when a device is read. Generated code has it up to date at its checkpoints.
- **Every load and store looks at the store queues and the cache as memory** (`Memory::inner`). Generated code does in functions where the tool saw such an address.
- **Literals are read from memory** when the instruction runs, so a program may change them without anybody knowing.
- **The program counter keeps its view of the memory**: in code that runs past the cache, `mova`, PR and literals are addresses past the cache, as on the processor. Generated code gives the addresses that it was translated at.
- **A loop that waits is run turn by turn.** Generated code goes to the next event at once.
- `ftrv` and `fipr` are always the exact ones.

## Untranslated code in a game

`fall_back(interpreter, table, ctx, base)`, called from `Host::missing`, interprets from ctx.pc until the function that began there returns. In between it is the counterpart of a generated function: it follows the calls that the
interpreted code makes, calls what is in the `FunctionTable` (generated functions, services of the host) and goes on when they come back, asks the host for the time, and leaves a jump into the middle of a translated function to
the frames that wait. It keeps the return addresses of its calls, the last 64, as a guess: a program that switches tasks, skips returns or changes PR is still run as it is written, with one more turn through the run loop. A handler of an
interrupt that is interpreted returns at its `rte`, so host frames do not pile up.

Off unless a bridge calls it. The bridges of the consoles depend on `sh` and not on this module: a port that wants it links `nue_legacy_sh_interp` and calls it in the `missing` of its own host.

## Tests

`tests/legacy/sh/interp`. Guests are assembled in C++; `single_*` and `interp_*` are headers of the tests.

| Test | Checks | Where the expected results come from |
|---|---|---|
| `single_sh2`, `single_sh4` | generated code against the interpreter. Every row alone and in the slot of `rts`, with registers that are different, twice the same, r0, r15; the FPU also where the tool knows the mode; every jump, call and return with 27 kinds of slot on the SH-2 and 35 on the SH-4, through registers that the tool can follow and that it cannot; `trapa`, `sleep`, `pref`. 16 states made by chance for each, half of them with main memory behind the registers and half with devices. Compared: all registers, main memory, `ctx.cycles`, what the host was asked for in its order, checkpoints. **No row is left out**: the test counts them, 142 and 209 | each other |
| `single_*`, mistakes | the same cases with an interpreter that is wrong on purpose, one mistake at a time, in every run of the test (`single_mistakes.hpp`): in each the test has to find results that are not the same | mistakes that are easy to make; several of them other recompilers of this processor had (research, `cpu_sh.md` 2.5 and 3.1) |
| `guests_chance` | 60 functions for each processor, put together by chance: loops in loops, jumps over a few instructions, returns in the middle, calls, tail calls, any instruction in any slot, pushes, products of memory, writes of SR, changing modes of the FPU (compiled with `SH_CHECK_MODES`). Generated code against the interpreter, 1,440 runs; in every other one the processor is stopped again and again, at other places on the two sides, and goes on from its context alone | each other |
| `guests_sh2`, `guests_sh4` | the guests of `legacy_sh`'s pipeline tests, interpreted: the first guest, slots, literals in slots, `longjmp`, a return that skips a level, two tasks; the exact time; interrupts at every place of a loop but its slots, ten thousand of them, in handlers, behind the mask, to elsewhere; `sleep`, `trapa`, loops that wait, code past the cache, store queues, the cache as memory | the listing of the first guest, assembled and run by hand in another model (research, `cpu_sh.md` 9.3); counted by hand; C++ |
| `guests_rows_sh2`, `guests_rows_sh4` | every integer, memory and system row, interpreted, from 16 states | `pipeline_model.hpp`, a second model that shares nothing with `ops/` |
| `guests_fpu_rows` | the 39 rows of the FPU, interpreted, in every mode | `fpu_model.hpp`, a second model of what moves bits; `fpu_vectors.inc`, exact fractions rounded once |
| `guests_fpu` | the floating point programs of `legacy_sh`, interpreted | by hand |
| `guests_mixed_sh2`, `guests_mixed_sh4` | the guests again, 14 times, each time with other functions taken out of the table: calls, returns, jumps, handlers and tasks between translated and interpreted code; how deep host frames go | as `guests_sh2` |
| `guests_run` | where `run` stops, when it asks the host, a bridge that only enters the interrupt, the messages of what stops a program, `fall_back` with another end | by hand |

The mistakes that the tests have to notice, for each group:

| Group | Mistake |
|---|---|
| integer | `addc` drops the carry; `and #imm` extends the sign; a product costs one cycle |
| memory | `mac.w` forgets bit 0 of MACH; `mov.l @Rn+,Rn` moves what it loaded; `mov.w` does not extend the sign |
| system | SR keeps bits that do not exist; `ldc.l @Rm+,SR` moves Rm in the bank that comes |
| control | `bt/s` decides after its slot; `jsr` and `rts` read their register after it; the slot of `bsr` sees the old PR, the slot of `rte` the old SR |
| fpu | `fadd` rounds to the nearest whatever FPSCR says; `fmac` rounds the product too; the halves of a pair are exchanged |

The guests of the pipeline and of the FPU, their models and their expected results belong to the tests of `legacy_sh` (`tests/legacy/sh`); these tests run them through a `CodeModule` with one function, which is the interpreter
(`interp_program.hpp`). `single_*` takes the cases of integer, memory and system instructions as they are translated there. `make_single.cpp` makes what is not there: the jumps, the programs put together by chance, and the cases of the
FPU once more, with their time counted.

What `single_*` found when it first ran: nothing in the translation of 209 rows. The one result of 51,840 that was not the same was the difference named above, a store queue in a function where the tool had not seen one, in the slot of
an `rte` that brought the other bank of registers.

## Origin

Nothing was brought. That every instruction is best compared alone and in the slot of `rts`, with several choices of registers and from random states, is the method of
[callumjenkins/saturn-recomp](https://github.com/callumjenkins/saturn-recomp) `a7dfd0329533ad20d6918a51d0ea52b1cca812e5`, `recomp/selftest.py` (MIT), as the family's research describes it. No code of it is here.
