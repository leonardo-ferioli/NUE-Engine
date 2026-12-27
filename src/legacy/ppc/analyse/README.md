# `analyse/`: functions, switches, constants

A game's file says where its code lies and where it begins, seldom more. This folder finds the functions, where each `bctr` goes, and what in the program never changes. It fills
`Unit::functions`, `jump_tables`, `gqr_known` and `pipe_stores` (`recomp/unit.hpp`), and needs no configuration. `find_functions()` is the way in; `analyse()` (`analysis.hpp`) does
the same and gives the notes back that the other one prints.

| File | What it does |
|---|---|
| `functions.cpp` | the order: helpers, what the loader and the configuration say, what the code leads to, relocated pointers, words that look like pointers, gaps |
| `code.*` | every word decoded once, and a byte of marks per word |
| `explore.*`, `resolve.cpp` | follows the code from each start; switches and what they lead to take turns |
| `machine.*`, `step.cpp`, `accesses.*` | what a register holds: a number, an index with its limits, the entry of a table |
| `flow.*` | that machine over the blocks of a function, joined where paths meet, until nothing changes |
| `jumps.*` | from what is in CTR to a table |
| `shapes.*`, `trial.cpp` | how functions begin and end; whether something is one |
| `seeds.cpp`, `gaps.cpp`, `helpers.cpp` | the places where functions start |
| `extents.cpp` | functions, one behind the other; second entries |
| `constants.cpp` | GQRs that nobody writes, stores to the write-gather pipe |

## Implemented

**Starts**, in the order of trust: the entry, `Program::functions`, `[[function]]`; the targets of calls, followed from there; prologues (`stwu r1`, `mflr` with a store of it: CodeWarrior,
Green Hills, GCC, SN Systems); `Program::pointers`, except the entries of tables that were read; words of data and pairs of instructions (`lis`, `addi` or `ori`) that hold an address
placed as functions are, behind a return, padding, an unconditional branch, data; and what is left between functions when every path of it goes over instructions and ends in a return or a
jump to a function. On the Cell a pointer in data counts when it is a descriptor: the code, and then the TOC, also between the functions.

**Extents.** A function reaches from its start to the last instruction that something leads to before the next start, or as far as the loader or the configuration says. What lies between
two functions and is no function belongs to nobody. A jump leaves the function when it goes before its start, past the start of another one, to something that begins like a function or
stands behind zeros, or comes right after the stack frame was given back. A jump or a pointer into the middle of a function divides it there when no jump passes the place; otherwise the
function becomes flat, with the place among its `entries`.

**Switches.** Tables of addresses in data, tables of distances behind the `bctr` (their base from the TOC, from a constant, from a register or the frame), rows of `b`, bodies of one size,
runs of instructions that something jumps into. Entries of one, two or four bytes, shifted or not. The number of entries is the limit of the last comparison on every path, signed or not,
or what a mask leaves; without one the table ends where its entries stop being labels of the function, or at its first case. Every label has to be an instruction. A table of distances behind its `bctr` is
known by its own numbers when its address is not: it ends where its first case begins. The `switch` looks at the
register that still holds the number, or else at the address in CTR. In the second case an entry of 0 is left out, and going there stops the program.

**Helpers**: `_savegpr_14`, `_restgpr_14` with and without `_x`, `_savefpr_14`, `_restfpr_14`; `_savegpr0_14`, `_savegpr1_14` and their counterparts; `_savevr_20`, `_restvr_20` on the
Cell. Each label is a function that runs on into the next.

**Constants.** `gqr_known[n]`: no `mtspr` in the image writes GQR n, by 912 + n, or by 896 + n on the Espresso. Code of `host_functions` and `restore_context` does not count, because it
is not translated. `pipe_stores`: the address is in the 32 bytes of the pipe on every path from the start of the function, made by instructions or loaded from a constant (a section that
cannot be written, or through r2).

## Noted, and no problem

A line on stderr, with an example of each, and the tool goes on:

- a `bctr` whose table cannot be read, in a function with a stack frame, or with code behind it that nothing leads to. The function is flat. The code behind the `bctr` counts as its own up
  to the next function, and every word of data that names a place in it is an entry;
- a relocated pointer to something that is no function.

A `bctr` in a function without a frame, with nothing of the function behind it, counts as a tail call through a pointer.

## Missing

- `mtlr rX; blr` to a place that the code made is not recognised: name such a function in `flat_functions`.
- Landing pads of C++ exceptions (`extab`, `.gcc_except_table`) are not read.
- More than one TOC in a program: an absolute table whose address is read through another TOC than `Program::r2` is not found. (One behind its `bctr` is.)
- A `bctr` in a function without a frame whose cases are the last thing in it, when neither the loader gave a size nor the data names the cases, passes for a tail call. The program stops
  with the address when it goes there.

## Differences from the console

- Calls follow the calling convention: r14 to r31, r1, r2 and r13 come back as they were. A function that changes r31 for its caller could turn a proof wrong.
- `gqr_known` looks at one program. When a module that is recompiled apart (REL) writes a GQR, turn `static_gqr` off for all of them.
- The words of tables in the code are zero in the tool's copy of the image after the analysis, so that nobody takes them for instructions. The game's memory has them, and the hash is the
  one of the file.

## Speed

One pass to decode, one to follow the code, two over the gaps, two or three over the data; the machine runs only in functions with a `bctr`, and in all of them when there is a pipe.
`analyse/size.cpp` makes a program of two million instructions in 40,000 functions, without symbols, and prints the time: half a second on the Linux runners of the CI.

## Tests

All of them run in CI on Linux x64, Linux ARM64 and Windows x64. The tools are not built for Android.

- `tests/legacy/ppc/test_analyse.cpp`: starts and extents, on both kinds of processor, with symbols and without.
- `analyse/switches.cpp`: the fifteen shapes of `switches.hpp`, a module without addresses, and jumps that are no table or none that can be read.
- `analyse/constants.cpp`: stores that go to the pipe, more that must not count, GQRs.
- `analyse/size.cpp`: the large program, and one function with a hundred switches in a row.
- `analyse/run.cpp` runs a program without a single symbol, made of every shape and of functions that are found in every other way (`make.hpp`), recompiled without configuration, and
  once more with registers in locals.

Not tested: the code of a real game, of any of the four consoles. The shapes are written after descriptions and other projects' tests, not after a compiler's output.

What is after decomp-toolkit (`LICENSE-decomp-toolkit.md`): the idea of the machine and its values, the prologues, the first words of the 750 family's helpers, the order seeds, calls, gaps.
