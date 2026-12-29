# An interpreter of MIPS guest code

The instructions of the family's processors, one at a time, on the same contexts, memory and `ops/` functions as recompiled code. Module `nue_legacy_mips_interp`, option `NUE_WITH_LEGACY_MIPS_INTERP`, off by default; it
brings `nue_legacy_mips` and nothing else: no recompiler, no decoder from outside.

It is there for two things:

- **The reference of the recompiler's tests.** A guest function run both ways must leave the same registers, the same memory, the same time, and must have asked the host the same things.
- **Code that nobody saw at build time**, behind `Host::missing`: a module that a game writes into memory, a patch, a function that the analysis did not find. Whether a game does this is its project's choice; the
  owner decides whether it is ever a default.

```cpp
#include "nue_legacy/mips/interp/interpreter.hpp"

Interpreter<AllegrexContext, psp::Memory> interpreter(&table);

interpreter.run(ctx, base, until);                      // what Host::run does, for a program of which some code, or all of it, has no translation

void missing(Context& ctx, uint8_t* base) override {    // or: translated code runs as always, and only what is missing is interpreted
    if (table.enter(ctx, base) || interpreter.fallback(ctx, base)) return;
    Host::missing(ctx, base);
}
```

Interpreted and translated code mix in both directions. Where the function table has a function, that one runs; the interpreter goes on wherever it left `ctx.pc`; code made with `checked_returns` is entered at any of its
labels. Host functions are functions of the table too. A call that is interpreted uses no stack of the host. The object holds nothing of a thread: one serves all threads of a machine.

`InterpreterOptions`:

| Field | What |
|---|---|
| `profile` | `Profile::iop` for the PlayStation 2's I/O processor, whose context is the R3000A's. The others are known by their context |
| `geometry` | the PlayStation's geometry engine: the five functions of `nue_legacy/ps1/gte/gte.hpp`. Without it the registers are plain words and commands go to `Host::cop2`, as in `recomp.h` |
| `checkpoints` | on: charges guest time by the numbers of the recompiler (`emit/flow_cost.cpp`) and asks `Host::checkpoint`, when the context has a slice |
| `code` | where code may be, as offsets from `base`. Empty: everywhere. A bridge that uses `fallback` in a game should fill it: a call through a wild pointer then stops with its address and does not run data |

The library has it for the memory of each console: `<R3000Context, ps1::Memory>`, `<R3000Context, ps2::IopMemory>`, `<R5900Context, ps2::EeMemory>`, `<AllegrexContext, psp::Memory>`, `<Vr4300Context, n64::Memory>`. For
another memory include `src/legacy/mips/interp/run.hpp` and write `template class nue::legacy::mips::Interpreter<...>;` in a `.cpp` file.

## The files

| File | What |
|---|---|
| `include/nue_legacy/mips/interp/interpreter.hpp` | the interface |
| `run.hpp` | `step`: one instruction with what the one before left (`Pending`: a jump whose slot this is, a load on its way); `run` and `fallback`: the walk, the function table, checkpoints, loops that only wait |
| `word.hpp`, `frame.hpp` | the fields of an instruction and its cost; what a group works with |
| `flow.hpp`, `integer.hpp`, `access.hpp`, `system.hpp`, `coprocessors.hpp` | jumps and branches; whole numbers; loads and stores; what the host answers; moves, loads and stores of the coprocessors, the geometry engine |
| `fpu_vr4300.cpp`, `fpu_allegrex.cpp`, `fpu_r5900.cpp` | coprocessor 1 |
| `r5900.cpp`, `mmi.cpp`, `vu0.cpp`, `vu0_vector.cpp` | the Emotion Engine's own: the second multiplier, 128-bit integers, vector unit 0 in macro mode |
| `allegrex.cpp`, `vfpu.cpp`, `vfpu_vector.cpp`, `vfpu_matrix.cpp` | the PSP's own: additions for whole numbers, the vector unit |
| `<processor>_<console>.cpp` | the instantiations |

A group is a function that carries an instruction out and returns true, or returns false when it is not one of its own: the same shape and the same subjects as the groups of `emit/`. It decides which bits an instruction
reads and writes. What comes out is in `ops/*.hpp`, for both, so nothing is described twice, and both can be wrong in the same way: that an operation gives what the console gives is the business of the tests in
`tests/legacy/mips`.

## Coverage

Everything that the recompiler translates (`coverage_*` asks both about some four million words for each processor). It refuses what the recompiler refuses, except words with bits in a place where their instruction has no
field: the decoder of the recompiler takes these for data, the processors do not look there, and here they do what they do without those bits.

| | `r3000a` | `iop` | `vr4300` | `r5900` | `allegrex` |
|---|---|---|---|---|---|
| whole numbers, `hi`, `lo`, loads, stores, branches, `syscall`, `break` | yes | yes | yes, 64 bits | yes, 64 bits | yes |
| likely branches, the twelve traps | - | - | yes | yes | yes |
| `ll`, `sc` | - | - | yes, `lld` and `scd` too | - | yes |
| coprocessor 0, through the host | moves, `rfe` | moves, `rfe` | moves of 32 and 64 bits, `tlb*`, `eret`, `bc0*` | moves, `tlb*`, `eret`, `ei`, `di`, `bc0*` | moves, `eret`, `bc0*` |
| coprocessor 1 | - | - | singles, doubles, both values of `FR` | singles that are not IEEE, the accumulator | singles |
| what only this one has | the geometry engine | - | - | the second multiplier, `sa`, MMI, `lq`, `sq`, vector unit 0 | `ext`, `ins`, `seb`, `clz`, `min`, `madd`, ..., the vector unit |

## Where it differs

From recompiled code:

- **A branch in the delay slot of a branch** is carried out, on every processor. The recompiler reports it, and with `allow_unresolved` does the same in the simple cases.
- **A load in the delay slot of a jump** (R3000A) is always one instruction late. Translated code gives the value early where it does not know the target (`early_loads` in the tool's `analysis` file).
- **Overlays and code that changes**: it runs what is in memory now. There is nothing to tell it.
- **A function that comes back somewhere else** (`longjmp`, a coroutine): `fallback` follows it, and hands it to its callers when these look where `ctx.pc` is, as the host and code with `checked_returns` do.
- **The PSP's vector unit rounds to the nearest** always. Translated code follows coprocessor 1 when a function that sets no mode is called while another one is set ([ops_vfpu.md](../ops_vfpu.md)).
- **System calls with a code above 1023** and words with bits outside their fields run here. The recompiler refuses them (below).
- **An instruction that does not exist** goes to `Host::unimplemented` with its word when it is reached; if the host comes back, the program goes on behind it.

From the processors, the same as recompiled code:

- An address that is not a multiple of the access's size raises no exception.
- Guest time is one cycle for an instruction and more for the multiplier and the divider. Caches and memory are not counted.
- Interrupts are taken at checkpoints, which are jumps, not between any two instructions.
- The target of a branch in a slot is counted as each processor does it: from the slot of the second branch on the R3000A and the VR4300, from the second branch itself on the R5900 (recorded on a console). For the PSP nobody
  knows; it does as the R5900.
- The R5900's registers for breakpoints and for counting (24 and 25 of coprocessor 0, with a second number in the low bits of the word) are refused with a number other than 0, as in the recompiler: `Host::cop0_read` has no
  place for it.

Speed: it decodes each word every time it meets it. That is enough for tests and for the odd function of a game; a program that is interpreted as a whole will not keep up with its console.

## What the comparison found

- **No difference in translated code.** Every function of the family's guests but the one that waits for ever, 48 times each, and 1361 functions made of every instruction that has a translation, came out the same both ways:
  registers, memory, guest time, and what the host was asked with the registers at that moment. On x64 with Linux and Windows and on ARM64 with Linux, trial by trial.
- **The decoder does not name the register that `sc` and `scd` write.** They leave in rt whether they stored; rabbitizer's tables say that rt is only read, and `Instruction::writes()` (`decode/`) passes that on.
  `emit/flow_constants.cpp` knows better and says so. The analysis (`analyse/state.cpp`) does not: a register that held an address counts as holding it after an `sc` of the same register. It would take a program in
  assembly language that jumps or loads through that register to notice. The place to mend it is `decode/instruction.cpp`, beside the other exceptions to the tables.
- **The recompiler refuses `syscall` with a code above 1023.** rabbitizer gives the field ten bits; it has twenty, and `Host::syscall` hands all of them over. The tool says that such a word is no instruction.
- **The recompiler refuses instructions with bits outside their fields**, which the processors run. As a rule that is right, because such words are nearly always data; a program that does contain one stops the tool with its
  address.

## Tests

In `tests/legacy/mips/interp`, as `nue_test_legacy_mips_interp_...`:

| Test | What it checks | Where its truth comes from |
|---|---|---|
| `guests_r3000`, `_vr4300`, `_r5900`, `_allegrex`, `_vfpu` | every function of the guests of `tests/legacy/mips` (`pipeline_*`, `fpu_*`, `ee_*`, `allegrex`, `vfpu*`), 48 times each with registers and memory at random, interpreted and translated: the whole context, the memory, every question to the host with the registers at that moment, the guest time. One function has a line of C++ in its translation, and must come out different | the other way. Neither is right by itself: the values of the consoles are in the tests of the guests |
| `every_r3000`, `_vr4300`, `_r5900`, `_allegrex` | the same for guests that a program writes (`make_every.hpp`): each instruction that the recompiler translates, without jumps and branches, 8 times with registers and numbers at random (the same register everywhere, `$0`), between others at random | the other way |
| `coverage_mips`, `_r5900`, `_allegrex` | that both know the same instructions and charge the same time for them, and that a word with bits outside its fields does what it does without them | the recompiler's decoder and groups |
| `registers` | that an instruction writes no general register that the decoder does not name, and that nothing depends on one that it does not name as read: the analysis and the load delay rest on this | the interpreter, with other values in all registers that are said not to matter |
| `run_r3000`, `run_others` | the programs of the pipeline tests with everything interpreted, and with every second function translated, through `run` and through `fallback`: calls and jumps across, `longjmp` through both, the load delay, guest time to the cycle, events, waiting loops, imports, overlays, the geometry engine, a branch in a slot, code that arrives while the program runs | `mips/pipeline_checks.hpp`: ps2autotests (recorded on consoles) and the source of each function |
| `single_step` | the R3000A against [SingleStepTests/r3000](https://github.com/SingleStepTests/r3000): 55 instructions, 1000 cases each, with a load on its way and a branch around them. Needs the folder with the `*.json.bin` files (`v1`) in `NUE_R3000_TESTS`, and is skipped (77) without it, as in `legacy-mips.yml` | the vectors, which come from an emulator. Misaligned accesses, which raise an address error there, are counted and left out |

## Origin

| What | From | Licence |
|---|---|---|
| the interpreter, its decoder and its tests | NUE's own | |
| the rule for a branch in the slot of a branch on the R3000A and the VR4300, and for a load on its way | read in [ares](https://github.com/ares-emulator/ares) `620acad1fa87ad7e04abc1994621e21932693064` (`ares/ps1/cpu`, `ares/n64/cpu`) and in the vectors of [SingleStepTests/r3000](https://github.com/SingleStepTests/r3000) `51e227447d0b93882a8f13c87c6cee72819efdd3`; no code of either | ISC, (c) 2004-2025 ares team, Near et al: [licenses/ares-emulator__ares.txt](../licenses/ares-emulator__ares.txt). MIT, (c) 2025 SingleStepTests: the vectors are not in this repository |
| the rule on the R5900 | recorded by [ps2autotests](https://github.com/unknownbrackets/ps2autotests) `97469ffbed8631277b94e28d01dabd702aa97ef3`, `tests/cpu/ee/branchdelay.expected` | ISC, (c) 2014 ps2autotests project contributors: [licenses/unknownbrackets__ps2autotests.txt](../licenses/unknownbrackets__ps2autotests.txt) |
