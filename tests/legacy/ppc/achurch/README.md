# Andrew Church's processor tests

`ppc750cl.s` and `cell-ppu.s`, by Andrew Church, as they were at https://achurch.org/cpu-tests/ on 2026-12-26. Each file says: "No copyright is claimed on this file". They are not changed
here. Each is one routine that tries every instruction of its processor, forms that no compiler makes included, looks at the results itself and writes down the wrong ones. Their author
says that they ran without a failure on a real Espresso (Wii U) and on a real Cell, except for the absolute branches, traps and system calls of the first and the traps and system calls
of the second, which a program there cannot try.

| File | SHA-256 |
|---|---|
| `ppc750cl.s` | `9d15ef92ca0470a99bac72661f74a6f12e035bcd96a85819c761b5852ad097be` |
| `cell-ppu.s` | `3a11e7f75f8f50e09ba2c2ca02b4128a8cbba46abe2e66763eed95a3260acc00` |

## How they run

`guest.cmake` assembles them with GNU as where CMake finds `powerpc-linux-gnu-as`, which writes the 64-bit objects of the Cell too (`-a64`). The workflow installs it on Linux x64
and Linux ARM64, and fails where it cannot. On Windows there is none, nor in the job that builds each module alone, so there the four tests report themselves as skipped. `make.cpp`
takes the code out of the object file (`object.hpp`) and makes a guest of it: **one flat function** of twenty thousand instructions, because the routine calls places of its own,
returns through any register and jumps through CTR. That makes it a test of flat functions as much as of the instructions. It is compiled without the optimiser, which took eight
minutes over the four of them.

| Test | Routine and switches | Options of the recompiler |
|---|---|---|
| `nue_test_legacy_ppc_achurch_espresso` | `ppc750cl.s`, `HAVE_UGQR=1` | as they are |
| `nue_test_legacy_ppc_achurch_broadway` | `ppc750cl.s`, `CAN_SET_GQR=1` | `exact_single` |
| `nue_test_legacy_ppc_achurch_cell` | `cell-ppu.s` | as they are |
| `nue_test_legacy_ppc_achurch_cell_exact` | `cell-ppu.s` | `exact_single` |

`ppc750cl.s` also gets `IGNORE_FPSCR_STATE=1` (no operation sets the status bits of FPSCR here) and `TEST_RECIPROCAL_TABLES=1` (every bit of the estimates). Absolute branches, system calls and
traps stay on in both: the code lies where they need it, and the hooks do what the files ask for. `cell-ppu.s` has no switch for FPSCR, so `make.cpp` puts the instructions of the
other file's switch into its routine `check_fpscr`; results are compared as before.

## What comes out

Ran in CI on Linux x64 and on Linux ARM64 (`legacy-ppc`, run 52071359798). Where ARM64 differs from x64, its number stands behind the stroke.

| | espresso | broadway | cell | cell_exact |
|---|---|---|---|---|
| places that try an instruction | 1,892 | 1,892 | 1,944 | 1,944 |
| places that fail | 260 / 243 | 144 | 166 / 157 | 108 |
| an exception is enabled in FPSCR, and does not come | 120 | 120 | 38 | 38 |
| a status bit of FPSCR, or CR1 made of them | | | 64 | 64 |
| which NaN, without `exact_single` | 85 / 68 | | 38 / 29 | |
| an operand that no single holds, without `exact_single` | 31 | | 20 | |
| a word with reserved bits set, which the recompiler refuses | 19 | 19 | 5 | 5 |
| a double in a paired instruction | 4 | 4 | | |
| `stwcx.` to another address than `lwarx` | 1 | 1 | 1 | 1 |

Every other place gives what the consoles gave: all integer, branch, load, store and vector instructions, and with `exact_single` every bit of every floating-point and paired
result that does not depend on an enabled exception. The lists are `known_*.inc`, one line per place with its reason (`known.hpp` says where each is explained). The tests fail when a
place fails that is not in its list, and when one in the list no longer does.

- **Refused words** are encodings with reserved bits set (`fadd` with something in the field of frC, `mulhwu` with OE, `mtcrf` with bit 11, `sc 1` on the Cell). The processors ignore
  the bits; the recompiler's table has no such instruction, and `make.cpp` puts a nop in its place. Compilers do not make them. One of the tests of `mtcrf` counts its failure twice and writes it
  down once: the 260 and 144 places are 261 and 145 for the routine.
- **A double in a paired instruction**: three of the four are described in `../paired/README.md` (7). The fourth was not known: `ps_rsqrte` of a register whose first half is far outside the
  singles (0x7FEFFFFFFFFFFFFF, or the smallest denormal double) gives the second half an exponent of 0 or -1 on the console, whatever it should be. Here it is the estimate of the second half.
  That is offsets 0x122A8 and 0x12340.

## The two hosts

With `exact_single` both hosts fail in the same places. Without it 22 entries of `known_espresso.inc` and 8 of `known_cell.inc` hold for ARM64 only (`Host::Arm64`), and 39 and 17 for
x86-64 only (`Host::X64`):

- **The NaN of an operation without a result** is negative on x86-64 and positive on ARM64, as on the consoles. So `fadd`, `fdiv`, `fmadd` and their like are right on ARM64 and wrong on x86-64,
  and `fnmadd` and `fnmsub`, which change the sign after it, the other way round.
- **Of two NaNs** x86-64 takes the first and ARM64 a signalling one before a quiet one. The consoles take the first in the order A, B, C. ARM64 also gives `fmsub` the NaN of B with its
  sign changed.
- **One rounding.** ARM64 has an instruction for `a * c + b`; the tests on x86-64 are built without `-mfma`. In four pairs of places C has more bits than the 25 that the 750 family
  takes, in the mode that rounds toward zero: one of each pair is right with one rounding, the other with two (`Why::NoSingle`).

## How to look at a failure

The test prints a line for each: the offset from the start of the routine, the word, the instruction, and the six words that the routine wrote down, whose meaning the comments at the head of
each file explain (as a rule the wrong result, then CR or FPSCR). To find the line of the source, assemble it with a listing: `powerpc-linux-gnu-as <switches> -aln=listing.txt ppc750cl.s`.
