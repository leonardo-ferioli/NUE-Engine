# nue_spu_recomp

Turns a program of an SPU into C++: `nue_spu_recomp <config.toml>`. What it writes calls the operations of `nue_legacy/cell_spu/ops.h` on local variables and is run by `run()`
(`nue_legacy/cell_spu/runtime.hpp`), which knows it again by its bytes. It is a program for a development machine, and a library (`nue_spu_tools`) for tests.

| folder | |
| --- | --- |
| `analyse/` | which words are code, where functions begin, where branches to a register go |
| `recomp/` | the configuration, the program file, registers, the C++, the files |
| `tool/` | the program |
| `cmake/recompile.cmake` | recompiled programs in a build: `nue_spu_guest_test()`, `nue_spu_translate()` |
| `include/nue_legacy/cell_spu/code.h` | what the generated code includes |

## The configuration

```toml
[main]
file = "tasks/physics.elf"      # an SPU program file, or the bytes of a piece of code. Paths count from the configuration
out = "code"                    # the folder for what is written
name = "physics"                # else from the file's name. The image is physics_image, a function physics_01A40
files = 4                       # physics.0.cpp to physics.3.cpp, cut by address
```

| key | |
| --- | --- |
| `address` | where a raw image lies. A program file says it itself |
| `relocatable` | the program finds out where it lies (SPURS jobs, position independent code): one translation for every address that is a multiple of 16. `address` may be left out |
| `entry` | where it begins, when that is not the program file's entry or the first byte |
| `end` | no code from here on |
| `segments` | which of the program file's, from 0: for overlays, which share their addresses. Each gets a configuration of its own |
| `functions` | more places where a function begins: what is only called through a pointer that the tool did not find, such as an interrupt handler |
| `entries` | places that something leads to, inside of functions or not |
| `outside` | addresses of code that something else puts into the local store. Branches there are no mistakes |
| `comments` | the instruction above each line |
| `allow_unresolved` | problems do not make the tool fail: the generated code gives these places to the host or to the interpreter |
| `bytes` | `false`: the image carries only the hash of the code it was made from, for a port that must not contain the console's code |
| `loop_checks` | `false`: loops do not look whether the thread ends, an interrupt waits, or the code has changed. Such a loop has to come to a channel or to its end |
| `exact_float` | single precision by integers, without the host's floating point |
| `float_flags` | whether single precision leaves its flags in FPSCR. By itself the tool does it for programs that read them (`fscrrd`) |

A switch that the tool did not read, or one place more for a branch:

```toml
[[table]]
at = 0x1234                     # the branch: bi, bisl, biz ...
address = 0x1240                # words there ...
count = 7
base = 0x1240                   # ... each plus this. Or, instead of the three:
labels = [0x1300, 0x1340]
```

An unknown key, a file that is not there and a damaged one are errors. So are, in code that certainly runs, a word that is no instruction, a branch or a call to where the program has
nothing, and code that runs on into nothing. In code that only may be some they are notes. The exit code is 1 then, and 2 without an argument.

## How it finds code

Only following it tells: tables and numbers lie between functions, and most words are some instruction.

- Certain are the entry, what the configuration and the symbols of type FUNC name, targets of branches and calls, and the instruction behind a call of a function that comes back.
- Tried are what lies behind a `stop`, behind a call that seems not to come back, labels without a type, words of data and numbers in the code that lead to `stqd $0, 16($1)`, and numbers in
  the code that lead between other code. When the way from there meets a word that is no instruction, it was none.
- `brsl $n, .+4` only asks for the program counter. A branch to itself waits for good.
- A branch to a register: the tool follows numbers through the registers, through loads from the file's data, sums and rotations, as far as a switch or a constant needs it. Otherwise three
  words or more behind a `bi` that all are places with code, as addresses or as distances from there, are its table. The ABI is believed: `$80` to `$127` and the stack pointer survive a
  call, and what else a program keeps over one is unknown afterwards.

A wrong guess costs time and no correctness: each branch compares the register with the places that were found, and everything else goes back to `run()`.

## What it writes

One C++ function for each function of the program, with a label for each place that something leads to. `switch (ctx.pc)` at its beginning enters it elsewhere: behind calls, channels and
stops, at targets of backward branches, at places whose address the program makes. What several functions share belongs to the one it lies behind, and the others end in a call of it
(`musttail`: the host's stack does not grow).

- Registers are local variables. They are taken from the context where they are read, and given back where control can leave: before calls, channels, stops, at the end. So the host sees
  them as they are at each of its calls.
- A call is a call of the host. When the function comes back to somewhere else, or something ended it, the caller returns as well, and `run()` goes on at `ctx.pc`. Functions that may call
  themselves in the end look at the host's stack: past 192 KiB they go by way of `run()`, which begins with an empty one.
- Whether the thread ends, an interrupt waits or the code has changed is looked at before every call and after it, after every channel, at backward branches, and at a branch that allows
  interrupts.
- The image reaches from the first instruction to behind the last one, with the tables in between. The tool notes when the program stores into it: such an image does not count any more once
  that has happened. A relocatable one takes every address of its own as `base +` a number.

## Not as on the console

- An interrupt is taken at the places above, and not between any two instructions.
- A program that changes its code without `sync`, a transfer or `code_written()` runs its old code on, as long as no such thing happens. On the console it is undefined.
- `sync` leaves to `run()`, which compares the whole image: some microseconds.
- Accepted and without effect: hints, `nop`, `lnop`, `mtspr`. `mfspr` gives 0.
- Not here: time (nothing counts cycles), and the 16 bytes behind a branch that a console has fetched already when they are written.

## Tests

`tests/legacy/cell_spu/guests.cmake` declares them. The programs are written by the tests; each runs recompiled and interpreted, and registers, local store, program counter and every question to
the host, with the registers of that moment, have to be the same. In all but `dynamic` and `unresolved` nothing may be left to the interpreter.

| test | |
| --- | --- |
| `..._first` | a loop over a mailbox that blocks, with another thread at its other end; the thread ended while it waits |
| `..._flow` | one case for each way of going: calls with two links, through registers, switches of three kinds, shared ends, recursion, conditions, absolute addresses, stops inside of calls, channels, interrupts, `bisled`, `sync`, 200,000 calls that do not come back, asserts; loops that only another thread ends |
| `..._compute` | every instruction that computes, loads or stores, six times each in random order on random numbers; with the flags of single precision, and with `exact_float` |
| `..._maze` | three random programs of 40 functions, 150 runs each, with interrupts in every third; one without `loop_checks`, one without `bytes` |
| `..._relocatable` | a raw image at three addresses |
| `..._dynamic` | a second program by DMA, a third one over it, an instruction that the program changes and changes back |
| `..._unresolved` | what the tool calls a problem, with `allow_unresolved` |
| `..._refuse_*` | what the tool does not take, and what it says |
| `..._analyse` | what is found in programs of a few instructions; local stores full of noise |
| `..._beside` | the two functions of `recompile.cmake` together |

All of them pass in CI (`legacy-ppc.yml`) on Linux x86-64, Windows x86-64 and Linux arm64, and with the module built alone. Android and iOS build neither the tool nor these tests, so `code.h` and
the generated code have not even been compiled there, nor on an Apple machine.

No program of a real game has been through the tool: what its compiler writes was taken from the documentation of its ABI, and how well the tool finds the switches and functions of such a program
is not known. What it misses is interpreted, and `missed()` of `runtime.hpp` says where.
