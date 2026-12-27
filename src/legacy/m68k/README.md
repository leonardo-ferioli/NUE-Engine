# legacy_m68k: a 68000 that interprets

`m68k::M68000` ([m68k.hpp](../../../include/nue_legacy/m68k/m68k.hpp)): the sound processor of the Saturn. Its program is a file of the game, uploaded to sound memory while the game runs, and everybody who plays Saturn games
interprets it: at 11.3 MHz there is nothing to gain by translating it. The module names no console.

Module `nue_legacy_m68k`, option `NUE_WITH_LEGACY_M68K`, tests `nue_test_legacy_m68k_*`. It depends on nothing but `nue`, for the log.

```cpp
struct Board : m68k::Bus { ... };               // 8 and 16 bits, 24-bit addresses
m68k::M68000 cpu(board);
cpu.reset();                                    // before that it is halted: run() lets the time pass
int left = 0;
for (each sample) left += 256 - cpu.run(256 + left);     // an instruction is never cut: what it took too long comes off the next run
cpu.set_interrupt(level);                       // whenever the board's lines change, also from inside a bus function
```

Every object has its own registers and its own bus, and nothing is static: several run in turns, or each on a host thread of its own. One object belongs to one thread at a time.

| File | What |
|---|---|
| `m68k.cpp` | the public class |
| `processor.hpp` | the processor inside: registers, bus, time, flags; what all instructions are made of |
| `run.cpp` | from one instruction to the next: interrupts, tracing, `stop`, reset, halting |
| `exceptions.cpp` | traps, refused words, address errors, the change of stacks |
| `address.cpp`, `decode.cpp` | effective addresses; from a word to its instruction |
| `move.cpp`, `arithmetic.cpp`, `decimal.cpp`, `multiply.cpp`, `bits.cpp`, `control.cpp` | the instructions |

## Covered

| | |
|---|---|
| Implemented | every instruction of the 68000 with every addressing mode that it takes; all other words are illegal, with lines A and F apart. User and supervisor with a stack each. The interrupt levels through the automatic vectors, level 7 when it comes. Traps, `chk`, `trapv`, division by zero, privilege, tracing, address errors with their fourteen bytes, and halting when those cannot be written. `stop`, `reset` (the bus is told, and may reset the processor: `Bus::reset_instruction`). The clocks of each instruction, with those of products, quotients and shifts by the numbers in them. The accesses to data in the chip's order, also those that no program means: `clr`, `scc` and `move sr` read before they write, `movem` reads one word behind its list |
| Accepted, without effect | nothing |
| Missing | what the Saturn's board does not have: bus errors (nothing on the bus can refuse an access), vectors that a device puts on the bus, and the lines with which another chip takes the bus |

Logged once for each processor, as a warning under `m68k`: a word that is no instruction, an access of 16 bits at an odd address, and halting. A driver that runs into one of them has lost its way.

## Where it differs from the chip

- **Nothing is read ahead.** The 68000 has read two words more than it has run. A program that writes over one of the next two words still runs the old one there, and the new one here; and a device in program memory would see the reads of
  the program at other moments. The time is the same: an instruction pays for its own words, a jump for one more (`processor.hpp`).
- **The time of an access is a little off within its instruction.** `clocks()` counts the accesses and the pauses in the order in which they are written here; the sum is exact, the place of a pause is not always.
- **Unknown, and settled by choice**: the Z flag that `chk` leaves for a value of 0 (set), and the program counter in the frame of an address error that happens while another exception is entered, or while a return address is pushed on a
  stack that is odd.

## Tests

| Test | Checks | Where the expected results come from |
|---|---|---|
| `program` | the 26-byte program of the Saturn's end-to-end guest, with its clocks; a sound driver in small: an interrupt that saves registers and walks over voices, a main loop with a call; a board whose RESET resets the processor; the same program in one run, in slices of any length and beside a second processor; `end_run` and `clocks` from a bus function | assembled and worked out by hand |
| `modes` | the addressing modes with their extremes, as source and destination, in each size; the stack pointer that stays even; one register twice in an instruction; `lea`, `pea`, `jmp`, `jsr` | addresses worked out by hand |
| `words` | each of the 65,536 words: instruction or not, its length, its clocks; for the user which are refused | the operation code map and the tables of the M68000 user's manual, section 8, typed in as rows (`words_map.hpp`). Three numbers there are what the chip does (the public suite) and not what the tables are quoted with: named in that file |
| `results` | values and flags of sums, logic, address registers, decimal numbers, shifts, products, quotients, bits, from all pairs of edge values and thousands by chance; the clocks of shifts, products and quotients | a second model in C++: 64-bit numbers with and without a sign, decimal numbers as numbers, shifts from single bits |
| `exceptions` | each exception: its frame, stack, vector, clocks; the user and the supervisor; the sixteen conditions with every setting of the flags; tracing; address errors; halting | the manual, by hand |
| `interrupts` | the levels against each mask, waiting, level 7, `stop`, one inside another, during tracing, raised and taken back by an access | the manual, by hand |
| `order` | the accesses that a device sees: halves of long words, reads before writes, `movep`, `movem`, the stack | tables of accesses; the public suite |
| `steps` | every word from eight states made by chance, 524,288 steps: registers, clocks, all accesses with their values, with address errors of every kind | `chip_model.py`, a second model in Python that shares nothing with this code. **It agrees with all 317,500 cases of SingleStepTests/m68000**, which come from a simulation of the chip's microcode: registers, memory, clocks, accesses to data. `chip_steps.py` writes the numbers (`chip_steps.inc`), and tells a single step in words |
| `single_steps` | the 317,500 cases themselves | the suite's files. Skipped (77) unless `NUE_M68K_STEPS` names their folder |

### The public suite

[SingleStepTests/m68000](https://github.com/SingleStepTests/m68000) at `64b253116a3de04aaac4346c43680960dc9b67e5` (MIT), 127 files, is never stored here. `bash src/legacy/m68k/ci/single_steps.sh <folder>` fetches it into the folder unless
it is there, builds this module alone and runs `single_steps` with `NUE_M68K_STEPS`; the folder may be the one that the job `suites` of `legacy-sh8.yml` keeps between runs. No job calls the script yet: what has run all 127 files is
`chip_model.py`, and the processor is compared with that in every run of `steps`. The author of the suite calls all files but TAS and TRAPV verified; the model agrees with those two as well.

## Origin

Written for NUE. [Musashi](https://github.com/kstenerud/Musashi) `313ebf1bd9f4d0d93341eb5ce21fd8a119e9dbdd` (MIT) was the other way and nothing of it is here: it keeps its state and its bus in globals, wants a host program for its
instruction table, and SoftFloat's headers for a floating point unit that a 68000 does not have.

Read, not copied: [sconus/saturn-recomp](https://github.com/sconus/saturn-recomp) `1ed1a6e1bfb540e9d70426e370dc1d67da8714bd`, `runtime/m68k` (MIT), as a description; that RESET resets the processor on the Saturn's board is from there. What
the manual leaves open (the flags of decimal numbers, of `chk` and of quotients that do not fit, the clocks of `divu` and `divs`, the order of accesses, the frames of address errors) was worked out from the results of
SingleStepTests/m68000.
