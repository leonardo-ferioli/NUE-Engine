# The 32-bit recompiler against others

Three suites hold what `nue_arm_recomp` writes for the ARM7TDMI (ARMv4T) and the ARM946E-S (ARMv5TE) against something that shares nothing with it: instructions that were recorded,
two interpreters by another author, and test images for the Game Boy Advance. This folder has what they share.

| Folder | What runs | Against |
|---|---|---|
| `../../a32/single_step` | 2,880 single instructions, a function each | the recorded state and bus of an ARM7TDMI (SingleStepTests) |
| `../../a32/random` | 3,491 functions for the ARMv4T and 3,753 for the ARMv5TE, eight states each | armajitto's interpreters |
| `../../a32/roms` | an image of ours with 22 tests; `arm.gba` and `thumb.gba` of gba-tests when they are there | the tests in the images |
| here | `state.hpp` the common state; `oracle/` the interpreters behind one interface, with their corrections; `plant.hpp` errors to put in; `suite.cmake` | |

## Tests

| ctest | What |
|---|---|
| `nue_test_legacy_arm_a32_single_step` | the emitter on the recorded cases: registers, banks, both kinds of status register, every load and store with its address, size and data |
| `..._single_step_oracle` | the ARM7TDMI interpreter with its corrections on the same cases: whoever judges the random functions is judged here |
| `..._single_step_fault_1` to `_3` | the same code with an error in it has to fail |
| `..._random_random4`, `..._random_random5` | the random functions |
| `..._random_fault_1`, `_3` | the same with an error in it has to fail |
| `..._roms_own`, `..._roms_wrong` | the image of ours, and the same with a test that fails: the harness has to name it |
| `..._roms_arm`, `..._roms_thumb` | the two images of gba-tests; skipped without them |

