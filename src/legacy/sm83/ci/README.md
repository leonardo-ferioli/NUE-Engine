# Tests of other projects for the Game Boy's processor

`suites.sh <folder>` is what the job `suites` of [legacy-sh8.yml](../../../../.github/workflows/legacy-sh8.yml) runs for the Game Boy. It fetches each suite at a fixed commit into the folder, which the workflow keeps from one run to
the next, builds the program that runs it, and fails when a case does. Nothing of these suites is in the repository. Linux, from the root of a checkout, with CMake, Ninja, clang and git.

| Suite | Commit | Licence | What runs | What it says |
|---|---|---|---|---|
| [SingleStepTests/sm83](https://github.com/SingleStepTests/sm83) | `f9c30210245dd691661db39f5ace022c465ecc2f` | MIT | `nue_test_legacy_sm83_vectors <folder>/v1`: 498 files with 1,000 cases each through `sm83::step`: registers, memory, and address, value and kind of the access in every machine cycle | the interpreter does what another emulator's processor (ares, as the suite's README says) does: a second opinion, not a measurement of the console |

Left out of it: `10.json` and `76.json`. STOP and HALT take three cycles there by convention; here their time is the run loop's and the console's. The address and value that the files give for a cycle without an access are what lies
on the bus from the one before, and are not compared. The suite has no interrupts, no banks and no double speed.

Translated code needs no suite of its own: `nue_test_legacy_sm83_single` and `_ram_each` compare it with this interpreter, instruction by instruction.

At its end the script runs `suites_consoles.sh <folder>`, if that is beside it: the suites that need a whole console (package `gb-title`).

By hand: `nue_test_legacy_sm83_vectors <folder> 10` takes ten cases of each file. Without a folder the test is skipped, which is what `ctest` does with it.
