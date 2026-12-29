# a64/analyse: finding 64-bit code

From a module of the Switch to its functions, and for every `ret` and `br` what it means. `function.hpp` is what the emitter gets. Offsets are relative to the image, as in the file: the
console decides where a module goes. Code made by clang (what the SDK ships), GCC, and by hand.

| File | What it does |
|---|---|
| `function.hpp`, `analyse.cpp` | the contract with the emitter; the module's memory; the way in |
| `code.hpp`, `memory.hpp` | every word sorted once by where it goes next; constants, and pointers that the loader writes |
| `eh_frame.cpp` | unwind tables: beginnings, sizes, landing pads |
| `functions.cpp`, `names.cpp` | who else says that a function begins somewhere; stubs of imports; names that say something |
| `examine.cpp`, `graph.cpp`, `effect.cpp` | one function by itself: its blocks, what it calls, where it leaves to; what an instruction reads and writes |
| `values.cpp`, `machine.cpp`, `state.hpp` | registers, stack slots and flags as expressions, and what each instruction makes of them |
| `facts.cpp`, `solve.cpp`, `jumptables.cpp` | what is known at the beginning of a block; from an expression and conditions to numbers; the jumps |
| `returns.cpp`, `spins.cpp` | where the x30 of a return comes from; loops that wait for another thread |
| `find.cpp`, `gaps.cpp` | the whole module, until nothing changes; functions that nothing calls |
| `report.cpp` | problems, notes, the summary, `<name>.analysis.txt` |

## How it works

Unwind records, symbols, stubs and the options say where functions begin. Each is examined by itself, on as many threads as the machine has: calls and ways out give new ones. What is learnt
about a function (it never comes back, it reads a word behind its call) sends its callers round again. When nothing changes any more everything is asked once more who leads to it, first
from what is certain, then from guesses, and what only a mistake had led to is taken back. Then come the pointers in data, the addresses that code makes, and the words between functions.

A jump through a register is not recognised by the bytes before it. The value of the register is followed back over the blocks as an expression, `0x1040 + ([0x20000 + x0] << 2)`, with the
conditions of the way; a comparison, a mask or a minimum bounds the index, and every index gives a place. So it does not matter in which order a compiler puts the instructions, whether the base
was made before the loop, or whether the index was put on the stack in between.

## Idioms

"Option" is what helps when it is not found: a line in the options file of `nue_arm_recomp`. The tool prints the lines for a switch as they have to be written.

### Switches

| Written by | Code | How it is recognised | Option |
|---|---|---|---|
| clang | `cmp w0, #n` `b.hi` `adrp`, `add` `adr x10` `ldrb w11, [x9, x8]` `add x10, x10, x11, lsl #2` `br x10` | distances of one byte, in words, from a place in the function | `[[switch]]` |
| clang | the same with `ldrh w11, [x9, x8, lsl #1]` | of two bytes | |
| clang -O0, older clang | `ldrsw x8, [x9, x0, lsl #2]` `add x9, x8, x9` `br x9` | of four bytes, from the table | |
| GCC | `ldrb w1, [x1, w0, uxtw]` `adr x2` `add x1, x2, w1, sxtb #2` | signed distances from a place in the middle | |
| GCC, by hand | a table behind the `br`, in the code | the table is no code; `Analysis::constants` has it | |
| any, not relocatable | `ldr x8, [x9, x8, lsl #3]` `br x8` | whole addresses: relocations, or numbers in a module that has none | |
| clang | `sub w8, w0, #10` before the comparison | the first number is not 0 | |
| clang | `cmp` `ccmp` `b.hi`; two comparisons; `cmp` and `csel` for a minimum; `and w8, w0, #7` alone; `cbz` in front | conditions together; a minimum; the bits that are left | |
| clang | base and table made before a loop; the index copied, or kept in x19 over a call | what every way into the block agrees on | |
| clang -O0 | the index written to the frame and read again | slots of the frame are followed, by their distance from sp and x29 | |
| clang | a table that chooses one of two bases; a table of tables | up to three bounded values together | |
| clang | `csel x8, x9, x10` `br x8` with two `adr` | one of two places | |
| clang | `goto *labels[*p++]` | nothing counts the labels: the table is read for as long as it leads into the function and until the next table begins. A note says how many places that gave | `[[switch]]` |

A table that nothing bounds and whose entries have one or two bytes is a **problem**: such entries lead somewhere near whatever they are. The text has the lines for the options, with what was
read. With `allow_problems` the places that were read are the switch, and another number stops the guest with `SwitchMiss`. The same holds for a jump that is worked out from something
unknown. A row of pointers whose first entry leads out of the function holds functions: that jump is a tail call and goes through the table of functions at run time.

### Calls and returns

`ways` has every `ret` and `br`:

| Way | When |
|---|---|
| `Return` | x30 is what the function was entered with, or was read from the place in the frame where that was put, on every way |
| `ReturnOrGo` | on some ways: the running code compares. Also `br xN` when xN may hold the link |
| `Go` | x30 came out of memory that is not the frame: `longjmp`, the unwinder's last step, a switch of stacks |
| `Switch` | above |
| `Jump` | any other `br`: a tail call, or a method through a pointer |

| Code | What it means | Option |
|---|---|---|
| `b` out of the function | a tail call; the place becomes a function | |
| code that goes on into the next function | the same, without the `b` | |
| `adrp x16` `ldr x17` `add x16` `br x17` | a stub: `Analysis::stubs` has the name of the import. With `bti c` in front it is an ordinary function that jumps through a pointer | |
| `adrp x16` `add x16` `br x16`; a single `b` | a veneer or a thunk; `analysis.txt` says where it goes | |
| `bl`, then a word that is no instruction, and the callee does `ldr w0, [x30]` `add x30, x30, #4` | `after_word` | |
| a function without a way back: endless, ends in `brk`, leaves only for others like it | nobody comes back; the code behind its calls is not looked at. The offset goes into `no_return` for the emitter | `no_return` |
| `abort`, `__cxa_throw`, `nn::diag::detail::AbortImpl` and their like, by name | the same | `no_return` |
| the last instruction of a function of known size is a call | the compiler knew that nobody comes back | |

### Where the guest comes back into the middle of a function

`resumes`, which the emitter makes places to go on from:

| Place | Found by | Option |
|---|---|---|
| landing pads of C++ exceptions | `.gcc_except_table`: the calls that a record guards and where they land | `landing_points` |
| behind a call of `setjmp` | a function that stores x30, sp and x19 to x28 outside its frame and returns, or its name; also through a stub or a thunk | `landing_points` |
| a place in the function whose address it stores | `adr` and a store: a coroutine, a thread of its own making | `landing_points` |

A function that stores all that **and** goes on with an x30 from memory switches stacks: a note asks for a host function that changes fibers.

### Loops that wait

`spins` has branches back that close a loop which reads memory, stores nothing, calls nobody, and carries no register from one turn to the next: only another thread ends it. The emitter lets
others run there. A loop of `ldaxr` and `stlxr` is a retry and not among them.

### Boundaries

| | Rule | Option |
|---|---|---|
| A size from an unwind record or a symbol | wins, also over what begins inside | `[[function]]` |
| No size | up to the next function that something calls or names; its size is what is reached | `entries`, `[[function]]` |
| Something goes into the middle of a function | a function from there to its end or to the next such place, marked `part`. It works because the frame is the guest's: the part goes on with it | |
| Data in the code | literals and tables are found; declared ranges are never code | `[[data]]` |

### Functions that nothing calls

| Named by | Rule | Option |
|---|---|---|
| a relocation: methods, callbacks, `.init_array` | a function when everything that is reached from there is an instruction and every call and way out leads to code. A pointer into the middle of a function makes a part | `entries` |
| an address that code makes: `adr`, `adrp` with `add` | the same | `entries` |
| nothing: words between two functions | also has to end in a return, a jump, a branch to where a function begins, or an endless loop; what is refused is stepped over to behind the next instruction that ends a way | `entries` |

These are guesses (`guess`): what is wrong about them is a note and never a problem, and one that leads to a refused place is refused too. A guess that seems wrong waits until it is known
which of the functions that it calls come back.

### Unwind tables

`.eh_frame_hdr`, whose sorted index leads to the records, and without a usable index the records one after the other. Read are pointers of 2, 4 and 8 bytes and LEB128, absolute or relative to
their place, to the index or to the function; the augmentations `z`, `R`, `P`, `L`, `S`, `B` and `G`; lengths of 64 bits; tables of calls. A damaged table is a problem that names the place;
what could be read counts all the same. Reading stays inside the segments of the file.

## What it says

`unit.problems` is for code that is certain; each names the place and the option. `unit.notes` begins with a summary. `<name>.analysis.txt`, beside the generated code, has both and one
line for each function: extent, instructions, the program's own name, and what is special about it.

## Not found

- `setjmp` through a pointer, or one that keeps x29 and x30 but not all of x19 to x28 and has no name: `landing_points`.
- A switch whose bound was tested by the caller, or whose index went through memory outside the frame: `[[switch]]`.
- Tables that the program builds while it runs, and code that it loads or writes.
- Landing pads outside the function that they belong to (`-fsplit-machine-functions`): a problem says so.
- In a function that costs more than four million steps no table counts as understood: each of its jumps is a problem with the reason.
- Functions that nothing names and that stand behind a function whose jump is not resolved: the words there most likely belong to that jump, so they are left alone.
- `retaa`, `braa` and their relatives are no instructions here: the console's processor does not have them. The hints among the marks of branch protection (`bti`, `paciasp`) do nothing.
- `goto *labels[n]` at `-O0`, where the place goes through memory between the table and the jump: no switch, but the labels become functions of their own because the table names them, and the
  jump gets there.

## Tests

All of them pass in CI on Linux and Windows with x64 processors. No module of a console was at hand: what the SDK's own compiler writes is known from descriptions and from clang's output.

`tests/legacy/arm/test_a64_analysis*.cpp` assemble modules and compare with labels: `_switches` every form of the first table, with the size of the function known and without; `_returns` the ways,
functions that never come back or come back twice, words behind calls, loops that wait; `_eh_frame` tables built by hand, with and without an index, 32 and 64 bits long, cut off at every length
and with every byte changed; the main file the lists of functions. `_large` has 40,000 functions in 16 MB of code, of which the analysis is told one: the whole test takes 1 to 2 seconds on the
machines of the CI, with a limit of 60.

`a64/switches` recompiles every form of a switch and runs each with every number, without a case, and beyond the table. `a64/gaps` has ten functions that only a table names, one that nothing
names, `setjmp` and `longjmp` over 40 frames, a jump into the middle of another function and a word behind a call; the recompiler is told one function.

`a64/switches/compiled` is a compiler's own work: a C++ program (switches of many shapes, tables of functions, virtual methods, callbacks, `goto *`, `alloca`, code for exceptions) that the clang of
the build compiles for a 64-bit ARM processor with `-O0`, `-O1`, `-O2`, `-Os`, and with tables of four bytes. What is found is held against the symbols that the compiler left: every function,
every size, every switch, nothing that is data. Three of the builds are analysed again without unwind tables, from the address of one function. Then all eight are recompiled and run beside the same
source compiled for the host. Nothing throws there: that landing pads are found is tested, that a guest's unwinder gets to them is not. Where the compiler cannot make ARM code or lld is missing the
test does not exist, and CMake says so.

## Origins

- [valentderah/totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) `b0bafd0`, MIT: `recomp/jumptables.py`, translated and extended (`values`, `machine`, `facts`, `solve`, `jumptables`,
  `graph`), its reading of landing pads (`eh_frame.cpp`), and `tools/spin_waits.py`, which has its rule from [seedds/nxnative](https://github.com/seedds/nxnative) `6d34984`, MIT (`spins.cpp`).
  Licence: `licenses/totk-pc-recomp-MIT.txt`. New here: tables of addresses that the loader writes, tables without a bound, minimums, signed comparisons, functions without unwind tables, and
  everything about returns.
- The formats of unwind tables: the DWARF 4 standard, and the Linux Standard Base for `.eh_frame_hdr`.
