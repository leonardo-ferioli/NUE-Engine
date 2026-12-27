# run/common: program folders, stops, fibers

`nue::legacy_arm_program`, with the headers `nue_legacy/arm/{program,stop,fiber}.hpp`. The recompiler, the loaders of the four consoles and both run times stand on it; it stands on NUE's core alone.

| File | What it does |
|---|---|
| `program.cpp` | `program.txt` and `image.bin`: what a console's loader found in its file, read and written; `code_hash`, FNV-1a over the address and the bytes of each executable segment |
| `stop.cpp` | the end of a guest that cannot go on: the text goes to NUE's log, to stderr and to the handler, however long it is; `first_time()` for what is said once |
| `fiber.cpp` | host stacks: Windows' fibers there, elsewhere a switch without a system call for x86-64 and arm64 |

## Program folders

Every line of `program.txt` is checked: an error names the file and the line (`.../program.txt:12: function: not an address and a size`). Refused are unknown words, numbers with anything behind them,
segments that end outside the processor's memory, and an `image.bin` that is longer or shorter than the segments say. A name may hold anything: control characters, backslashes and spaces at its ends are
written `\xNN`.

## Fibers

- The page below a stack cannot be touched (Windows grows its stacks by a guard page of its own).
- Rounding and flush to zero belong to the fiber; it starts with those of whoever created it, on Windows too.
- What the C++ runtime keeps for a thread about exceptions belongs to the fiber: one may switch away inside a `catch`, and the next may throw. On Windows the runtime does that by itself.
- A fiber may go on on another thread of the host, one at a time.
- Under clang's address and thread sanitizers every switch is announced; without them there is nothing of that in the code.
- Not there: a processor other than x86-64 and arm64 (32-bit hosts have none of these modules).

## Tests

Each runs in CI on Linux (x64 and arm64) and on Windows; the Android compiler builds the library.

| Test | What it checks |
|---|---|
| `test_program.cpp` | everything of a program there and back, names of every kind, 22 damaged texts with the line of each, `code_hash` against a value from elsewhere, 100,000 functions and 200,000 pointers in less than a second |
| `test_program_fibers.cpp` | a hundred fibers that pass on to each other a thousand times each (15 ns for a switch on the arm64 machine) with values in registers and a rounding mode each; exceptions that are handled across switches; a fiber on twenty threads in turn; the page below the stack; 2,000 fibers one after the other |
| the same with `-fsanitize=address` and `-fsanitize=thread` | on Linux, where the compiler has them (`tests/legacy/arm/a32/interrupt/guest.cmake`) |
