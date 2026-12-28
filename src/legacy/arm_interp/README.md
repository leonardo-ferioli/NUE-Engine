# legacy_arm_interp: the 32-bit code that no translation covers

`nue::legacy_arm_interp`, option `NUE_WITH_LEGACY_ARM_INTERP` (off, brings `legacy_arm`), header `nue_legacy/arm_interp/interp.hpp`. An interpreter for the ARM7TDMI (`v4t`), the
ARM946E-S (`v5te`) and the ARM11 with VFPv2 (`v6k`) that works on the context of recompiled code. For what a game decompresses, builds or changes in memory, for functions that the
analysis missed, and for places in the middle of a function that are no row of the table.

```cpp
host.miss = &arm::a32_interpret_miss<arm::Isa::V4T>;             // the console's A32Host: instead of a stop. That is all a bridge has to do
```

| File | What it does |
|---|---|
| `run.hpp` | the way through the program: loops, calls, returns, polls, and who goes on when the guest is somewhere else |
| `core.hpp` | the processor, a template on architecture and memory; `v4t.cpp`, `v5te.cpp`, `v6k.cpp` make the six that exist |
| `arm.hpp`, `thumb.hpp` | the decoders of the two states: switches over the bits, which share nothing with the recompiler's table |
| `data.hpp`, `multiply.hpp`, `memory.hpp`, `system.hpp`, `media.hpp`, `vfp.hpp` | the groups of instructions. The arithmetic is that of recompiled code: `alu.h`, `media.h`, `vfp.h` |
| `misses.cpp` | what was interpreted, for the recompiler |

## What runs

- **ARMv4T**: complete, and most words that ARM's manual leaves open too, where the ARM7TDMI was recorded doing something with them: pc as a shift amount, an offset, a halfword; `ldm` and `stm` of no
  registers (pc moves, and the base by 64); fields that should be zero; `cmpp`. The recompiler refuses those, because in a file they are evidence of data. Here the guest is already there. A multiplication
  with pc and a transfer that moves pc as its base stop: what was recorded of them is wrong or not certain.
- **ARMv5TE**: complete, with `blx`, `clz`, `ldrd`, `strd`, saturation and the products of halves. Words that the manual leaves open stop, as in the recompiler, but for a block of no registers, which moves the
  base alone (GBATEK; nobody has recorded it).
- **ARMv6K**: the integer instructions, exclusive accesses, `cps`, `srs`, `rfe`, the thread register, and VFPv2 with short vectors.

Memory, system calls, coprocessors, polls and stops go through the context and its `A32Host` as for recompiled code; an interrupt may come at every instruction, and `poll` may take the guest elsewhere or end it. One
instruction takes one unit of the budget. A console that counts cycles gives a table with the names and the meaning of the recompiler's `[cycles]`, and then a function takes as long either way:

```cpp
constexpr arm::A32InterpCosts kCosts = [] { arm::A32InterpCosts k; k.thumb_s[0x08] = 2; k.thumb_n[0x08] = 4; /* ... */ return k; }();
host.miss = &arm::a32_interpret_miss<arm::Isa::V4T, &kCosts>;
```

Nothing of the code is kept: each instruction is read when it runs, so code that was overwritten between two calls, or by the instruction before it, is the new code.

## Beside recompiled code

A call of interpreted code to a function of the table is a C++ call, as in recompiled code, and a call to anything else is not: the same loop goes on in the callee, and only an `A32Frame` waits. So
50,000 calls within interpreted code take 8 bytes each and nothing of the host's stack. Both kinds of call leave the same frame, and `a32_resume` and this module ask the same questions of it: `longjmp`, a popped frame, a jump
instead of a call and a switch of threads work across both, in either direction. An interpreted loop that goes round for ever that way stays in one piece of the host's stack.

The interpreter gives the guest back as soon as it goes to a place that is a row of the table, by a branch, a jump or a return. Whether one is there is asked at each of these; the answer "no" is kept for
255 more times at most, and until the next poll, system call or translated call. A function that a console puts into the table meanwhile is taken a little later.

## Back to the recompiler

The interpreter is for the exception: the numbers below say what it costs. What it runs should become a translation where that is possible.

1. Play, and write the list when the game ends, or from a key of the developer's build: `arm::a32_write_misses("missed.txt")`. NUE's log names the first 64 places when they are met.
2. Put the file beside the options of `nue_arm_recomp` and name it there: `entries_file = "missed.txt"`. Lines are a hexadecimal address, with bit 0 for Thumb; anything behind it is for the reader.
3. Build and play again. The new functions call others that are met now for the first time, so there may be a second round, seldom a third.

What to know about the list:

- **"behind a call"** stands beside a place where one comes back from a call. No function begins there: the guest came to it by `longjmp`, a thread's switch or a thrown-away frame. As an entry it works, and cuts the function
  in two; `landing_points` with the same address leaves it whole.
- **Two processors, overlays.** The list has addresses and does not know whose. Each program takes those where it has code, and notes the others ("this program has no code there"). Where two programs
  share an address, both take it, and in the wrong one it can cut a function or make code of data: such programs want a list of their own each, with only their lines.
- **What stays**: addresses in memory where no program has code. Code that a game copies there from a fixed place belongs into the program as a segment with `stored_at` (`nue_legacy/arm/program.hpp`).
  Code that it decrypts or makes while it runs is the interpreter's for good.
- The list has room for 24,576 places.

## Accepted and ignored

`pld`; `sev`, and the A bit of `cps`; `setend le`; user mode for memory (`ldrt` and its relatives are ordinary accesses). `yield`, `wfe` and `wfi` ask the console's `poll` before the next instruction.
`bxj` is `bx`.

## Missing

- `setend be`, data in big-endian order: stops, and says so in the log.
- `bkpt`, `cdp`, `ldc`, `stc`, `mcrr`, `mrrc` and every coprocessor but 14, 15 and the ARM11's VFP are undefined instructions, and the ARM7TDMI has no coprocessor at all: `A32Host::stop` gets them,
  as from recompiled code.
- 32-bit titles of the Switch (`v8a32`), Thumb-2, NEON.

## Where it differs from the console

- A processor has fetched one or two instructions more than the one that runs, and the ARM946E-S and the ARM11 have a cache of instructions. Code that overwrites its next instructions still runs the old ones there, and
  the new ones here. Programs that change code on those two clean the cache afterwards, so that only a test sees it.
- C after a multiplication on the ARM7TDMI stays as it was; the processor leaves a value that ARM calls meaningless. `msr` cannot change to Thumb: only `bx` does.
- The cost of ARM946E-S and ARM11 instructions is that of the ARM7TDMI, and a multiplication always takes the same.

## Speed

Million instructions a second on GitHub's machines (commit `33a43723`, clang, one thread, other tests beside it): `tests/legacy/arm_interp/speed` runs a checksum, a sort, a recursion and, on the ARM11, a
product of vectors, translated and interpreted. Each number is the harmonic mean over the functions.

| | translated | interpreted | the same, with the costs of a console |
|---|---|---|---|
| ARMv4T, Linux x64 | 1,662 | 97 | 101 |
| ARMv4T, Linux arm64 | 1,892 | 131 | 123 |
| ARMv4T, Windows x64 | 970 | 58 | 56 |
| ARMv5TE, Linux x64 | 1,820 | 126 | 123 |
| ARMv5TE, Linux arm64 | 1,895 | 128 | 121 |
| ARMv5TE, Windows x64 | 1,478 | 92 | 55 |
| ARMv6K, Linux x64 | 1,787 | 142 | 137 |
| ARMv6K, Linux arm64 | 1,884 | 144 | 139 |
| ARMv6K, Windows x64 | 1,844 | 97 | 102 |

Single functions lie between 34 and 259 (without costs); Thumb is mostly faster than ARM. The numbers of the Windows machine are the least certain: the run before gave 150 where this one has 58. So
the interpreter takes 13 to 19 times as long as a translation. An ARM7TDMI at 16.8 MHz and an ARM946E-S at 67 MHz do at most one instruction in a cycle, so their processors would keep time on such a machine even when all of a game is interpreted, the second with
little to spare; an ARM11 at 268 MHz would not. There the interpreter is for what is left over. That is arithmetic with these numbers, not a game that was timed.

## Tests

`tests/legacy/arm_interp`, no game and no BIOS needed. All of them ran and passed in CI on Linux x64, Linux arm64 and Windows x64 (`f2bcc391`); for Android arm64 the module is compiled only.

| Test | What it checks |
|---|---|
| `calls` | written by hand on both sides: calls and returns between ARM and Thumb, interpreted and translated; frames thrown away across both; places in the middle of a translated function; 50,000 nested calls and 100,000 rounds without the host's stack; a C++ exception of the host |
| `polls` | what an instruction costs, when the console is asked and what it may do then; code that changes, also the next instruction |
| `state` | the ARM11's hints, modes, `srs`, `rfe`, thread register, barriers, exclusive accesses at refused addresses |
| `misses`, `loop` | the list; and a function that nothing points to, from its first interpretation through the file to the analysis and translation that have it |
| `scalar`, `media`, `vfp`, `flow`, `landing`, `interrupt`, `random` | the recompiler's own tests with the interpreter in its place (`stand_in`): cases worked out by hand for every group of instructions; the second models of ARMv6 and VFP; `setjmp`, `longjmp` and threads; an interrupt at each instruction; 7,600 random functions against armajitto's interpreters |
| `mixed` | one program with some functions translated and some interpreted, in many mixtures: the same results, and the host's stack stays where it is |
| `recorded` | 2,802 of the 2,880 recorded instructions of an ARM7TDMI (SingleStepTests): registers, banks, status, every access to the bus. 27 of them the recompiler refuses. The other 78 are wrong in the recording, set the bit for Thumb by `msr`, or move pc as the base of a halfword |
| `decode` | a million words for the three processors: this decoder and the recompiler's agree on which are instructions, but for the differences it lists |
| `image` | a Game Boy Advance image of our own from its first instruction to its last. With `arm.gba` and `thumb.gba` of gba-tests in `NUE_ARM_TEST_ROMS` it runs those too; CI does not fetch them, so **that part has not run yet** |
| `speed` | the table above, and the same answers from both |

The test `interrupt` changes one thing in the recompiler's guest: its handler loaded a sum, added to it and only then turned interrupts off. Recompiled code has no poll in between. The interpreter has one at
each instruction and lost what the inner interrupts added, as a console would.

**No game has run on it, and no console's timing was compared.** An empty block transfer on the ARM946E-S and the costs of the two later processors rest on documents alone.

## Origin

The order of the ARM and Thumb switches began as `runtime/interp.cpp` of [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b`, MIT (`licenses/ndskit-MIT.txt`); the calls,
the ARM7TDMI's behaviour, the ARMv6, VFP and the way back to the recompiler are written for NUE. The rows are in `docs/THIRD_PARTY_ARM.md`.
