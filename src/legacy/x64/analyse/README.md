# The analysis of nue_x64_recomp

From an image (`../image/image.h`) to functions, instructions, labels, jump tables and the flags that each instruction has to compute (`program.h`), which `../recomp`
writes as C++. x86-64 code can start at any byte and a wrong start decodes to plausible garbage, so code is decoded from known starts only, along its control flow. What
is unsure is asked of the image first and guessed last.

`analyse()` (`analyse.cpp`) runs the stages in this order; `mark_no_return`, `guess_functions` and `prune` again for as long as `prune` throws
something out.

| Stage | File | |
|---|---|---|
| `find_function_starts` | `starts.cpp` | the starts that the image and the configuration name |
| `build_functions` | `blocks.cpp` | instructions, labels, calls, tail calls; new starts on the way |
| `find_jump_tables`, for each function | `jump_tables.cpp`, over `slice.cpp` and `slice_bounds.cpp` | the switches |
| `mark_no_return` | `noreturn.cpp` | calls that never come back |
| `guess_functions` | `guesses.cpp` | functions that only their address or their place gives away |
| `prune` | `prune.cpp` | starts that are none |
| `compute_flag_liveness` | `liveness.cpp` | the flags that somebody reads |
| `write_analysis` | `report.cpp` | the result as TOML that `--config` takes back |

`code_map.h` keeps one byte for each byte of code (an instruction starts here, or goes on here), `uses.h` lists where a function goes that is not in it.

## What each stage does, and what it does not

**Starts.** Unwind data with exact extents, entry point, initializers, exports, the configuration's `functions`, `no_return` and `host_functions`. Entries that are chained to
another (Windows) are parts of that function: a jump there stays inside. A `size` in the configuration replaces the extent of the function's first part.

**Blocks.** Recursive descent. A function is decoded again, from nothing, when a start turns up inside it, when bytes it had read as code are a jump table, or when a call of
it turns out not to come back. Where the end of a function is not known it reaches to the next start, and a jump over filler (`0xCC`) to a multiple of 16 leaves it. What
follows a call and is no code, or is outside the function's extent, says that the call does not come back. Two streams of instructions over the same bytes are both kept.
The places behind `setjmp` and its kin (also when the import is loaded into a register just before the call, as at `-O0`), landing pads and catch continuations are resume
points. A path that runs into something that is not an instruction is a problem.

**Jump tables.** From the jump backwards through copies of registers, words on the stack and all predecessor blocks:

| | |
|---|---|
| The jump | `jmp reg` after `add` or `lea` of a base and an entry, `jmp reg` after a load, `jmp [base + index*8]`, `jmp [index*8 + address]` |
| Entries | 32 bits relative to the table, to the image or to any other known address; 64-bit addresses, relocated or not |
| Two levels | a table of bytes in front: its largest byte gives the number of entries |
| Number of entries, proven | `cmp` or `sub` with a number and `ja jae jb jbe je jne`; `test` with a mask; `and`, `shr` (also by how wide the value before it is: the upper two bits of a byte are one of four), `bextr`, a clamp with `cmov`, a constant, `popcnt` and its kin. The check may be on a copy, before or after the copy was made, or on part of the register where the rest is known to be 0. With several ways to the jump the largest bound counts, and one way without a check means no bound |
| Not proven | the table is read for as long as its entries are places in this function where an instruction can start, and until another table, known code or the first case begins; at most 256 entries when the index is a byte |

Entries outside the function are tail calls. The bytes of a table inside the code are data from then on. Tables are looked at again as more ways to their jump turn up. The
configuration's `jump_tables` win over all of this.

Not followed, and reported as a problem that names the key to use: a jump that adds a base to a table entry when either address cannot be found. Not recognised as a switch
at all, so they stay jumps to an address that is looked up at run time: entries of 8 or 16 bits, an index that is scaled by an instruction of its own, 64-bit entries in a
table whose address is itself loaded from memory. Checks with signed compares prove nothing.

**No return.** By name (`noreturn.cpp` has the list; `no_return_names` adds to it), also through a function that only jumps to the import; by address (`no_return`); and
deduced: every path ends in a trap or in such a call. Not deduced for a function that has a jump to an unknown place, a table without a proven length, a path into something
that is no code, a handler of exceptions of which it is not known where it goes on, or that never ends at all.

**Guesses.** Three sources: relocated pointers (in an image without relocations: words outside the code that would be addresses in it), addresses that code puts into a register,
and what stands between the entries of the unwind data (Windows: leaf functions need no entry). A candidate has to be outside every entry of the unwind data and outside what is
known to be code or a table, start at a multiple of 16 or with one of the usual first instructions, and decode without a contradiction on all its paths to their ends (the first
4096 instructions). `write_analysis` marks them.

**Pruning.** Only code that nobody goes to any more, guesses that run into something that is no code, and starts inside an instruction of a function that is known better. Where
the overlap begins behind a call and the start is one that something names, the call is taken not to come back instead. Two overlapping functions that the image or the
configuration both name stay both. Each decision is a line in `Program::notes`, which goes into the file of `emit_analysis_path`; none is a problem.

**Flags.** `Step::live_flags`: of the flags an instruction writes, or leaves undefined, those that some path reads before they are written again. An instruction that may leave
flags alone (a shift by `cl` or by a count that masks to 0, `rcl` and `rcr` by more than 1, repeated `cmps` and `scas`, `syscall`) does not end the life of the older ones.
Flags are dead at calls and returns, except:

- a jump that leaves the function keeps what its target reads first; a jump to an unknown place and a table without a proven length keep all six;
- a direct call keeps what the callee reads before it writes, and what a caller reads behind a direct call is alive at the callee's return, also through tail calls;
- in functions of `flags_cross_calls`, at calls of them, and everywhere with `flags_dead_at_calls = false`, all six live.

Not seen: an answer in the flags behind a call through a register or memory. Such functions belong into `flags_cross_calls`. The direction flag is always computed.

## Size

Vectors sorted by address, one byte of map per byte of code, no search over all functions for a single address. `nue_test_legacy_x64_analyse` analyses
60 MB of synthetic code twice, once with unwind data and once with every function and table listed in the configuration: about 69,000 functions, 15 million instructions
and 17,000 switches each time. On the machines of the CI, with three other tests running beside it, the whole test with both analyses took between 9 and
26 seconds in four runs, by the machine it got, and between 7 and 14 in one run with the first of them alone. That is one thread and synthetic code: a title has larger functions, more of
them entered through data, and more doubtful starts.

## Tests

| Test | |
|---|---|
| `nue_test_legacy_x64_analyse` | functions, extents, labels, tables and no-return calls, compared exactly: 23 ways to check an index, tables of addresses, of offsets in the image and with two levels, tables without a check, a table that had been read as code, cases that are functions of their own, chains of calls that do not come back, overlapping instructions, functions in pieces, one that runs into the next, each kind of guess, starts that are none; what was found given back as a configuration; 60 MB of code, every instruction counted |
| `nue_test_legacy_x64_liveness` | `live_flags` of chosen instructions: loops, writes that may not happen, switches, flags passed between functions |

All of it is code that the tests assemble. No image that a compiler made for a console has been analysed here; `nue_test_legacy_x64_image_pe` runs the analysis on an image with
exception tables, which it writes itself too.

## Sources

The design follows `src/legacy/x360/analyse` in shape. How functions, tables and leaf functions are found was read in Recomp-Framework (`win64/tools/translator/discovery.py`,
MIT), which forms of tables compilers write in the names of the tests of PS4Recomp (GPL: facts only). No code was taken from either.
