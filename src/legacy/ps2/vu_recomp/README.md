# PlayStation 2: vector unit programs, translated

A game uploads programs to the vector units while it runs, but it has a small fixed set of them. A port collects those that it meets, `nue_ps2_vu_recomp` makes a C++ function of each, and the port gives them back to
its `VectorUnit`. A translated program does what the interpreter (`ps2/vu`) does: the same registers, flags, memory and packets, in the same number of cycles. Everything else is still interpreted, so nothing depends on
the collection being complete.

Module `nue_legacy_ps2_vu_recomp`, option `NUE_WITH_LEGACY_PS2_VU_RECOMP`, depends on `ps2_vu`. Tests `nue_test_legacy_ps2_vu_recomp_*`. The family is described in
[src/legacy/mips/README.md](../../mips/README.md).

## How a port gets its translations

**1. Collect.** On the developer's machine, while the game is played:

```cpp
#include "nue_legacy/ps2/vu_recomp/programs.hpp"

vu1.met = [&](uint32_t start, uint32_t begin, std::span<const uint8_t> code) { vu_recomp::write_program("vu_programs", 1, start, begin, code); };
vu0.met = ...;                                             // the same with 0
vu_recomp::collect_targets("vu_programs");                 // once there are translations: also where their jumps through registers go
```

`met` is called once for each program without a translation. A program is one file, `vu<unit>_<start>_<begin>_<hash>.bin`; the hash keeps the same one from being written twice, so the folder can be collected over many
sessions. The folder is made of the game's code: it stays on the developer's machine, like everything the tool writes from it.

**2. Translate.** `nue_ps2_vu_recomp vu.toml`, with paths relative to the file:

```toml
[main]
name = "game"                     # game.h, game.cpp, game_programs
prefix = "game_"                  # before the name of every function; <name>_ when it is not given
output = "generated"
programs = ["vu_programs"]        # folders
files = 4                         # the functions in so many files, for compilers that work at the same time

[[scan]]                          # or programs inside a file: MPG packets, sections .vutext
file = "game.elf"
unit = 1
starts = [0x208]                  # besides those of MSCAL, MSCALF and vcallms in the file

[[program]]                       # about one program, by the beginning of its name
name = "vu1_0040"
targets = [0x180]                 # where a jump through a register goes
skip = true                       # leave it to the interpreter
```

It prints what is worth knowing about each program: jumps that can leave the translation, places the file does not have, words that are no instruction.

**3. Give them back.** The port compiles the files (`-fno-strict-aliasing`, linked with `nue_legacy_ps2_vu_recomp`):

```cpp
#include "game.h"
vu1.add_natives(game_programs);                            // both units can have the same list: a program of the other unit runs as if interpreted
```

`VectorUnit::run` takes a translation when start, place and hash of the code memory fit. Changed code has another hash, and is interpreted.

## What a translation is made of

One function for each program and start, `uint32_t f(VectorUnit&)`. The registers are a local copy, written back at the end and before anybody outside can look: at the end, when a packet is sent, when the limit is
reached. Every instruction is a call of [ps2/vu/operations.hpp](../../../../include/nue_legacy/ps2/vu/operations.hpp), the interpreter's own functions, with constants for the fields. What the pipelines do is worked out
while translating, for it depends on the path and never on the numbers:

| | In the translation |
|---|---|
| Cycles | one sum for each block. The limit is asked once for each block |
| Waits for registers, `waitq`, `waitp` | cycles in that sum |
| Q and P | arrive at the instruction where they are seen for the first time |
| MAC, status, clip flags | calculated only for the versions that somebody reads: an instruction can see one that is up to four changes old. The bits of status that stay are collected lane by lane |
| The old value of an integer register that a branch sees | kept only where a branch does |
| A place that is reached with different things on their way | translated once for each: the flags after two paths of different length, the second round of a loop that finds the quotient of the first |
| `xgkick` while a packet is still going | the only thing that is not known: asked at run time, with a way on for each length of the wait that makes a difference |
| Branches | `goto`. A slot is translated for each way its branch can go, also when it has a branch itself |
| `jr`, `jalr` | a `switch` over the returns of the program's calls, the constants that the program puts in that register, and the `targets` |
| E | the end, with one more pair, wherever that is |

| Folder | What |
|---|---|
| `programs/` | folders of programs; the search in files |
| `analyse/` | where a program can go (`places`), and with what on its way (`graph`), and which flags are read |
| `emit/` | the text of a function, the files |
| `runtime/` | what generated code calls, the model of the pipelines that translator and run time share, and `run_on` |
| `config/`, `tools/` | the TOML file, the program |
| `cmake/NueVuGuest.cmake` | `nue_vu_guest(<name> MAKER make_x.cpp)`: programs that a test makes, translated while the tests are built |

## What is interpreted all the same

A translation can stop being one in the middle: `run_on` takes the registers, the flags and everything on its way, and interprets **to the end of that program**. The result is the same; it is slower. It happens

- after a jump through a register to a place that is not in the `switch`. It is logged once, and with `collect_targets` written beside the program, for the next translation;
- where a place is reached in more than `states` different states (16), behind an `xgkick` in more than `waits` (4), and when a function would have more than `nodes` instructions (20,000). The tool says how often;
- where the program goes to code that the file does not have;
- in the last cycles before the `limit` of `run`: a program that never ends stops at the same instruction as interpreted, with the same registers;
- when the unit's number, or the sizes of its memories, are not those of the console's unit that the program was made for.

`VectorUnit` interprets from the start: programs without a translation, code whose hash is another one, and everything while `stops` asks for the D and T bits.

## Accepted and ignored, missing

| | |
|---|---|
| Bits D, T | nothing in a translation; with `stops` set the unit does not use translations |
| Bit M | nothing, as interpreted |
| Words that are no instruction, instructions of unit 1 on unit 0 | that half does nothing, as interpreted; the tool names the place, the run time does not |
| `xgkick` without a `kick` | passed over, one line in the log |
| Returning from `run_on` to the translation | missing: a loop that leaves it stays interpreted until the program ends |
| Packets of `MPG` that the game builds or decompresses at run time | the search in files cannot see them; `met` does |

Where translated programs differ from the console is what the README of [ps2/vu](../vu/README.md) says about interpreted ones: both have the same operations and the same rules. One thing is the translation's own: a unit 0
without `unit1` sees, behind its window, registers that all such units of a thread share.

## Tests

| Test (`nue_test_legacy_ps2_vu_recomp_...`) | What it checks | Where its truth comes from |
|---|---|---|
| `programs` `timing` `operations` `records` `transform` `unit` | the interpreter's tests of the same names, unchanged, on translations of all their programs; a program without one is a failure. Of `unit`, the two cases that bring translations of their own stay out | those tests: a PlayStation 2 for `records`, and what the README of ps2/vu says for each |
| `random` | 120 programs from the whole instruction set, with loops, calls, branches in slots and packets, from 12 sets of registers and memory: registers, flags, data memory, cycles, where MSCNT goes on, and at every packet its place, the memory and the registers. Then again over a limit. All of it twice: the second time with one state for each place, so that programs leave their translation everywhere | the interpreter, in the same process |
| `pipeline` | 4,000 streams of pairs through the model without values and through `vu::Timing`: the same cycle, flags, Q, P and old integer registers at every pair | `vu::Timing` |
| `paths` | programs written for one thing each: flags after two paths, Q a cycle early and in time, calls from two places, a jump through a table with a case that nobody collected, code around the end of the memory, MSCNT into the middle, packets of every length, every limit, `vcallms` with the registers of coprocessor 2, other code at the same start, memories of another size | the interpreter, and where it is known the answer itself |
| `tool` | folders, packets and ELF sections, the configuration, what the tool says about a program, the files it writes | files made by the test |

`paths` also prints how long the same loop takes both ways. Nothing was measured with a game.

## Origin

Everything here is NUE's own; no code was brought. Read for the behaviour of the unit, and not ported: [jpd002/Play-](https://github.com/jpd002/Play-) `fcca0c4ad8dc6cbc4f182194a067247a9c564f7c`,
`Source/ee/{VuAnalysis,VuBasicBlock,VuExecutor,MA_VU_Upper,MA_VU_Lower}.cpp` (BSD-2-Clause, (c) 2006-2026 Jean-Philip Desjardins), which makes machine code of blocks while a game runs. The rules of the pipelines are
those of [ps2/vu/timing.hpp](../../../../include/nue_legacy/ps2/vu/timing.hpp), whose README says where each comes from.
