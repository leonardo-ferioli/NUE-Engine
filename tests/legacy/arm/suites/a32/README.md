# The 32-bit recompiler against others

Three suites hold what `nue_arm_recomp` writes for the ARM7TDMI (ARMv4T) and the ARM946E-S (ARMv5TE) against something that shares nothing with it: instructions that were recorded,
two interpreters by another author, and test images for the Game Boy Advance. This folder has what they share.

| Folder | What runs | Against |
|---|---|---|
| `../../a32/single_step` | 2,880 single instructions, a function each | the recorded state and bus of an ARM7TDMI (SingleStepTests) |
| `../../a32/random` | 3,671 functions for the ARMv4T and 3,933 for the ARMv5TE, on eight states each | armajitto's interpreters, side by side |
| `../../a32/roms` | an image of ours with 22 tests, and `arm.gba` and `thumb.gba` of gba-tests when they are there | the tests inside the images |
| here | `state.hpp`: the registers in one layout. `oracle/`: the interpreters behind one interface. `plant.hpp`: errors to put in. `suite.cmake` | |

## Where it ran

In CI (`legacy-arm`), on Linux (x64 and arm64) and on Windows. Every job that runs tests fetches the two images of gba-tests first (`a32/roms/fetch.cmake`), and every test in both passes
on all three. A build that was given no images skips their two tests.
On the CI's Linux machine, with four processors, all of it compiles in about 25 seconds and runs in less than one.

| ctest, `nue_test_legacy_arm_a32_...` | What | Result |
|---|---|---|
| `single_step` | the emitter on the recorded cases: registers, banks, status registers, every load and store with its address, size and data | 2,775 cases run and right, 105 not run |
| `single_step_oracle` | the ARM7TDMI interpreter on the same cases, with its corrections and without | right with them; each correction is needed by some case, and nothing else is wrong without them |
| `single_step_fault_1`, `_2`, `_3` | the same code with an error in it: has to fail | fails |
| `random_random4`, `random_random5` | the random functions: registers, banks, status registers after each run, the memory after each function | 29,220 and 31,311 runs, all the same |
| `random_fault_1`, `_3` | the same with an error in it: has to fail | fails, in more than 200 runs each |
| `roms_own`, `roms_wrong` | our image, and the same with a test that fails on purpose | none fails; the harness names number 22 |
| `roms_arm`, `roms_thumb` | the images of gba-tests | none fails |

## a32/single_step

`make_cases.py` picked 64 of the 50,000 cases in each of the 45 files, once; `cases.bin` is in the tree. In each file one case for every reason below, one for each shape that is rare
or goes wrong easily (an exception return, a base in its own list, a shift by 0 and by 32), and the rest over all forms of the instruction, half of them with a condition that holds.
`generate.cpp` gives each word at its own address to the decoder and the emitter, without an analysis, and writes one C++ function. At run time all pages are empty, so that every access goes
through `memory.h` to `host->read` or `host->write`, as an access to a register of the console does, and is compared there with the recording.

Not compared, as in ares: C after a multiplication, bits 8 to 27 of the status registers, bit 4 of the saved ones, the low bits of an address that is jumped to.

### Not run

105 of the 2,880. `asides.cpp` has the table; the test demands that every row has a case, and that everything else is run. Over all 2,250,000 cases of the original these conditions
are exactly the ones that differ (counted once with a model of the emitter in Python, not in CI).

| The recording is wrong (after ares, which leaves out the same) | |
|---|---|
| `mrs` into pc; a multiplication with pc; `stm` at pc; `ldr`, `str` that move pc as their base; `swp` at pc | 9 |
| Thumb `0xDExx`: recorded as a branch, and it is the undefined instruction. The whole file `thumb_undefined_bcc` | 64 |

| The processor does something and NUE does not, on purpose (`src/legacy/arm/a32/decode/README.md`) | |
|---|---|
| `msr` that sets the bit for Thumb | 1 |
| fields that must be zero: rd of a comparison, rn of a move, the upper bits of a register offset, the low bits of `bx` | 7 |
| `ldm`, `stm`, `push`, `pop` of no registers | 3 |
| pc as a shift amount, as an offset, as a byte or halfword, as the base of `ldm` or of a halfword that moves it, into a status register, in `swp`, in Thumb's `cmp` and `add pc, pc`; a halfword as user mode; `msr` that names no field; both halves of a product in one register; Thumb `bx pc` between two words | 21 |

## a32/random

After ndskit's instruction test. `program.cpp` draws words within a class from fixed numbers and keeps those that the decoder reads as an instruction that can stand alone; the interpreter
decodes them anew. The guest is made while the project is built and recompiled by `nue_arm_recomp` like a game, with its analysis.

| Functions | ARMv4T | ARMv5TE |
|---|---|---|
| one instruction: data processing 900, single transfers 500, blocks 250, multiplications, swaps and halfwords 400, Thumb 900 | 2,950 | 2,950 |
| saturation, halves of registers, `clz` | | 200 |
| status register; coprocessor 15 on the ARMv5TE | 60 | 120 |
| loads of literals | 36 | 36 |
| sequences of 3 to 12 instructions, with forward branches and without, in both states | 420 | 420 |
| sequences that call others, which return early or go on in a third one, in both states | 180 | 180 |
| control flow by hand: loops, calls and returns, veneers, switches, both changes of state, modes and their registers | 25 | 27 |

A function starts on eight random states, a quarter of them in user mode. A state that leads it out of the data is dropped (148 and 153 of them; 7 and 8 functions have no other). The
numbers are written into the test, so that nobody loses functions without seeing it.

Left out because nobody describes it well enough: `ldrd` and `strd` at an address that is no multiple of 4, and with a base that moves and is loaded as well.

## The interpreters, and where they are corrected

armajitto's `fuzzer/interp/arm7tdmi.hpp` and `arm946es.hpp`, unchanged (`../../a32/third_party/armajitto`). The first includes headers of an emulator that is not public;
`oracle/stand_in` has as much of them as the names in that file need. Where the recording says something else, the recording counts. `oracle/oracle.cpp` changes what goes in or comes out:

| ARM7TDMI: recorded | armajitto |
|---|---|
| the base in the list of an `stm` goes out as it was when it is the first or does not move, otherwise as it is afterwards | as it is afterwards also when it does not move |
| `ldm`, `stm` with `^` move the base of user mode; with pc in the list that of the mode before the return | of the mode that runs; of the mode after the return |
| `movs pc` in user and system mode sets the flags of the result; `adcs pc` adds the carry from before the return | leaves them; adds the saved one |
| `msr` in user mode changes the flags alone; the highest bit of a mode is always 1 | changes the mode; takes what it gets |
| `ldrh` at an odd address turns the halfword in 32 bits | in 16 |
| `ldrt` and its relatives take the registers of the mode that runs | those of user mode |
| coprocessor 14 is an undefined instruction, as all others | answers |

For the ARM946E-S nothing is recorded. Corrected there: the base in the list of an `stm` goes out as it was (GBATEK; other emulators do the same), and the rows about `movs pc` with a carry, `msr`
and `ldrt`. That it moves the base of the mode that runs with `^`, and leaves the flags at `movs pc` in user mode, is what armajitto and NUE do; nobody has measured it.

## a32/roms

An image runs flat at 0x08000000 from its entry, with the memories of the console as pages, until it first reads 0x04000004 to wait for the picture. Then the number of the first test that
failed is in r12 (in r7 in `thumb.gba`). The decoder refuses nine words of these images on purpose; `run.cpp` does what the processor does there and goes on, which is also how a console could
do it. `own.hpp` has the tests of gba-tests that are hardest on that, translated, so that the harness is tested without the images.

```
cmake -DTO=<folder> -P tests/legacy/arm/a32/roms/fetch.cmake       # the two files at the pinned commit, with their checksums
NUE_ARM_TEST_ROMS=<folder> cmake --preset ...                      # or -DNUE_ARM_TEST_ROMS=<folder>
```

As a step of a workflow, before the one that configures (Windows gives its folder with backslashes); `legacy-arm.yml` has it like this and tries again when the network fails:

```yaml
- name: Test images for the 32-bit recompiler
  shell: bash
  run: |
    to="${GITHUB_WORKSPACE//\\//}/build/gba-tests"
    cmake "-DTO=$to" -P tests/legacy/arm/a32/roms/fetch.cmake
    echo "NUE_ARM_TEST_ROMS=$to" >> "$GITHUB_ENV"
```

## Errors on purpose

`plant.hpp` changes the generated text: 1 the carry of a subtraction is the borrow, 2 a word at an odd address is not turned, 3 the overflow flag is not written. Each is a test that has to
fail (`WILL_FAIL`); it ends with 0, and so fails, when the error does not show or anything else is wrong. `-DNUE_ARM_PLANT_FAULT="1"` builds only some of them, `-DNUE_ARM_PLANT_FAULT=` none.

## What was found

In the emitter, three things, repaired there (commit a902e1c): `^` with a base that moves, the flags of `movs pc` in user and system mode, and `ldrsh` at an odd address, which loads the halfword
and not the byte. The random functions and the images found nothing.

Open: on the ARMv4T `msr` sets bit 27 of the status register (Q of the ARMv5), and `mrs` shows it. The recording does the same, ares says that the processor does not.

## Origins

| | |
|---|---|
| [SingleStepTests/ARM7TDMI](https://github.com/SingleStepTests/ARM7TDMI) `e3097d8`, MIT | the cases, chosen: `../../a32/third_party/singlesteptests`. Made with an emulator (NanoBoyAdvance), not on a console |
| [StrikerX3/armajitto](https://github.com/StrikerX3/armajitto) `baa950a`, MIT | the interpreters: `../../a32/third_party/armajitto` |
| [vs-sr-dev/ndskit](https://github.com/vs-sr-dev/ndskit) `3d7135b`, MIT | the classes of random functions and the control flow, translated: `../../a32/random/licenses` |
| [jsmolka/gba-tests](https://github.com/jsmolka/gba-tests) `a7113b6`, MIT | the images, not in the tree; tests of `own.hpp`, translated: `../../a32/roms/licenses` |
| [ares-emulator/ares](https://github.com/ares-emulator/ares) `620acad`, ISC | which of the recorded cases are wrong: read, no code |
