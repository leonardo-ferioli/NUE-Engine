# a32/analyse: finding 32-bit code

From the entries of a program to its functions, and for every jump what it means: a return, a call, a tail call, a switch. `function.hpp` is what the emitter gets; it decides nothing
about control flow itself. ARMv4T, ARMv5TE and ARMv6K, both states, code made by ARM's compilers (`armcc`), Metrowerks (`mwccarm`), GCC, and by hand.

| File | What it does |
|---|---|
| `function.hpp`, `image.cpp`, `analyse.cpp` | the contract with the emitter; the program's memory; the way in |
| `values.hpp` | what a register can hold: a number, something unknown that keeps its identity, or an expression of those |
| `state.hpp`, `machine.cpp` | registers, stack and flags as values: what each instruction makes of them, and what is left where two ways meet |
| `facts.cpp` | what a condition says about the value that was compared |
| `tables.cpp` | computed jumps: the places that an expression can lead to |
| `walk.cpp`, `ways.cpp`, `helpers.cpp` | one function; what a jump means; helpers that read a table behind the call |
| `find.cpp` | the whole program: walks each function until nothing changes |
| `returns.cpp`, `shared.cpp`, `pointers.cpp`, `start.cpp` | who comes back, and where twice; code of several functions; functions that only a pointer names |
| `report.cpp` | problems, notes, the summary, `<name>.analysis.txt` |

## How it works

A function is walked from its entry along every way. Registers are followed as **values**: `r3 = [0x08001000 + (r0 << 2)]`. Where two ways meet, what differs becomes unknown, and a
block is walked again when more ways lead to it, so what is said about a jump is true for each of them. A comparison is a fact about a value, not about a register: it survives moves, other
comparisons, and other instructions in between. Conditions are followed as the set of flags that are still possible, so that `bxpl r12; popmi {r4, pc}` ends a block.

No idiom is recognised by the bytes of its instructions. The table below says what comes out of that for each.

## Idioms

"Option" is what helps when it is not found: a line in the options file of `nue_arm_recomp`. The tool prints the lines for a switch as they have to be written.

### Switches

| Written by | Code | How it is recognised | Option |
|---|---|---|---|
| ARM, Metrowerks, GCC | `cmp r0, #N` `ldrls pc, [pc, r0, lsl #2]` | what goes to pc is a word read at a constant plus an index; the condition bounds the index | `[[switch]]` |
| ARM, Metrowerks | `cmp` `addls pc, pc, r0, lsl #2`, then a row of `b` | the same without a load: each `b` is a place of the switch | |
| the same, signed | `cmp r0, #N` `bgt` `cmp r0, #0` `addge pc, ..`; `subs r1, r0, #k` `addpl pc, ..` | bounds from two comparisons, or from the sign of a difference | |
| GCC, Thumb (Game Boy Advance) | `cmp` `bhi` `lsl r0, #2` `ldr r1, =table` `add` `ldr r0, [r0]` `mov pc, r0` | a table of whole addresses, behind the jump | |
| Metrowerks, Thumb | `add r0, r0` `add r0, pc` `ldrh r0, [r0, #6]` `lsl #16` `asr #16` `add pc, r0`, also with bytes | offsets from pc; at both alignments, because each `pc` has its own value | |
| newer SDK of the Nintendo DS, ARM7 | `add r1, pc, r0, lsl #1` `ldrh r1, [r1, #4]` `add pc, pc, r1` | offsets from pc | |
| GCC -O2 | `ldrsb r1, [r3, r0]` `add pc, pc, r1, lsl #2` | the same, scaled | |
| by hand | `ldr r1, [r3, r0, lsl #2]` `add pc, r3, r1` | offsets from the table. An offset of 0 is a number without a case: at run time it stops | |
| by hand | a byte that chooses a word; `and r0, r0, #7` without a comparison | the bound of the innermost index; the bits that are left | |
| by hand | `add pc, pc, r3, lsl #n` into an unrolled loop, or into steps that each end in a jump | the code shows where the row ends | `[[switch]]` |
| ARM, Thumb | `bl __ARM_common_switch8_thumb`, `__switch8`, `__switch16`: a count and offsets behind the call | the callee reads memory at lr: it is run with the values of the caller, and where it goes names the places. They are landings, because the callee returns there | `[[switch]]` at the `bl` |
| GCC, Thumb | `bl __gnu_thumb1_case_uqi`, `sqi`, `uhi`, `shi`, `si` | the same; the bound is in the caller | the same |

A table that nothing counts is a **problem**, whose text has the lines for the options with what was read for as long as it made sense: up to the first case that the table itself names, or
the first word that is no address. A bound that is larger than the table is cut there too. A pointer table that is not behind the jump holds functions, not cases: with a bound they are certain,
without one they are guesses, and the jump goes through the table of functions at run time.

### Calls and returns

| Code | What it means | Option |
|---|---|---|
| `bx lr`, `mov pc, lr`, `pop {.., pc}`, `ldr pc, [sp], #4`, `pop {r3}; [add sp, #16;] bx r3`, `ldmdb r11, {r11, sp, pc}`, any register that holds the value lr had at the entry | a return | |
| `ldmia sp!, {r4, lr}; bx lr` above its own frame | a return for its caller: the frames of the host follow by comparing addresses | |
| `mov lr, pc; bx r3`, with `ldr pc, ..`, with a condition on both, with `b` | a call | |
| `add lr, pc, #n` or `ldr lr, =f` before a jump through a register | a call that comes back there | |
| `bl __call_via_r3` | a call of a function that is `bx r3` (`CodeFunction::through`); when r3 is constant, its place becomes a function | |
| `ldr r12, [pc]; bx r12`, `ldr pc, [pc, #-4]`, `bx pc`, `add r12, pc, #a; add r12, r12, #b; bx r12`, `push {r2}; pop {pc}` | a jump to a constant: a tail call | |
| `addhs r3, pc, #a; addlo r3, pc, #b; bx r3` | a jump to one of two functions | |
| Thumb `bls ok; bl default` | a far branch: the code there leaves with the frame of this function and never looks at lr, so it is part of it. Anything that may use lr stays a function | |
| a call with literals behind it, or of a function that ends in no return | nobody comes back | `no_return` |
| `add pc, r1, r2` that nothing explains | a problem | `[[switch]]` |

### setjmp, longjmp, threads

A function that stores its return address and a stack pointer outside its stack **returns twice**: `setjmp`, a coroutine switch, a thread's save. The places behind the calls of it are landings
(`landings = "auto"`), also when it is called through a veneer. If it stores an address of its own code as well (the Nintendo DS SDK does), that place is walked and becomes a landing. A
function that takes the stack pointer and the place to go to out of the same memory is a `longjmp`: nobody comes back from it.

`landings = "all"` is for programs whose own scheduler switches stacks at any call: every place behind a call or a system call. `landings = "none"` leaves only the landings that a function
cannot do without. `landing_points` names places that nothing shows.

### Boundaries

| | Rule | Option |
|---|---|---|
| Another function's entry | code ends there: a tail call, or falling into it | `entries` |
| A size that the program knows | wins over the walk. Who goes into the middle of such a function arrives at a landing | `[[function]]` |
| A tail that several functions have | up to 64 instructions each has a copy; a longer one becomes a function; if a loop of its owner goes through the place, it is a landing there | |
| Data | declared ranges are never code | `[[data]]` |

### Functions that only a pointer names

Relocations are addresses for certain; what is there may still be data. Without relocations every aligned word that is no code is looked at. It counts as a function when all of it decodes and
runs into nothing that is data, and when it opens with a frame or two things speak for it: code loads it as a literal, a neighbour in the table is a function, a table that code goes through names
it, its address was made from pc and stored, it stands behind the end of another function, it fills a gap between two. A lone `bx lr` in a table of methods is found that way; a string, a
picture or a row of small numbers is not. Text, code in which nearly everything has a condition, and instructions that no compiler writes are refused. A guess that the rest of the program
contradicts is taken back. All of this ends in notes, never in problems: `entries` or `entries_file` has what is still missing (what a run of the game missed).

In a relocatable program (CRO) a word without a relocation is a number.

## What it says

`unit.problems` is for code that is certain: a word that is no instruction, a way out of the program, into data or into its own literals, a switch without a bound. Each names the place, the
instruction before it, and the option. `unit.notes` begins with a summary. `<name>.analysis.txt`, beside the generated code, has both and the list of functions.

## Not found

- Tables that the program builds or decrypts while it runs, and code in memory that is empty in the file.
- A switch whose bound was tested by another function, or whose index went through memory other than the stack.
- C++ exceptions: the landing pads of the Nintendo 3DS's unwinder are named by its tables, which nothing here reads. `landing_points` takes them.
- `setjmp` called through a pointer that is not constant: `landings = "all"`.
- A helper whose table is read in a loop, or that calls something: `[[switch]]` at its call.

## Tests

Everything above ran in CI on Linux and Windows, and every line of the three tables has a test unless "Not found" says otherwise; ARM's and Metrowerks' own output was not at hand, their forms
are assembled from descriptions.

`tests/legacy/arm/test_a32_analysis*.cpp` assemble programs and hold blocks, sites, targets, landings and messages against labels. The guests `a32/switches`, `a32/returns` and
`a32/pointers` have the same code recompiled and run on the ARMv4T and the ARMv5TE: every form of a switch with each number, without a case and beyond the table, `setjmp` from both states over
300 frames, a coroutine, popped frames, functions with two entries, and eleven functions of which the recompiler is told two.

`a32/switches/compiled` is a compiler's own work: a C++ program (switches, tables of functions, virtual methods, callbacks, tasks, a function that never returns, `alloca`, variable
arguments) that the clang of the build compiles for the three processors, in ARM and in Thumb state, `-O2` and `-Os`. The analysis gets the address of one function. What it finds is held against the
symbols that the compiler left: every function, every instruction, nothing that is data. Then the program is recompiled and runs beside the same source compiled for the host. Where the compiler cannot
make ARM code the test does not exist, and CMake says so. `test_a32_analysis_large.cpp` has 20,000 functions and a limit of time (0.7 s on the CI's Linux machine).

## Origins

- [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b`, MIT: `recomp/discover.py`. The rules about pointers in data are translated from it (`pointers.cpp`); following constants, far
  branches, functions that return twice and the return of `ldr`/`pop` forms began there. Licence: `../../licenses/ndskit-MIT.txt`.
- [AetiasHax/ds-decomp](https://github.com/AetiasHax/ds-decomp) `3b2df91`, MIT: `lib/src/analysis/{function_start,illegal_code}.rs`, translated in `start.cpp`; its table forms of Metrowerks code
  are among the tests. Licence: `licenses/ds-decomp-MIT.txt`.
- [hoanglt1223/anygba](https://github.com/hoanglt1223/anygba) `6c9f1e6`, MIT: that functions without an exit do not return, and that the walk has to be done again when that is known. No code of it.
- fearkov/3dsrecomp (no licence) and any3ds (GPL-2.0), read only: that text and code full of conditions betray a wrong guess. The checks here were written from that sentence.
