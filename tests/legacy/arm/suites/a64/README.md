# The 64-bit recompiler against others

Three suites hold what `nue_arm_recomp` writes for the Cortex-A57 against something that shares nothing with it: results that were recorded on ARM processors, the tests of another
recompiler, and programs in C++ that a compiler made for both machines. This folder has what they share.

| Folder | What runs | Against |
|---|---|---|
| `../../a64/traces` | 1,396 forms of floating-point and vector instructions, a function for each word | VIXL's recordings of ARM processors; on an ARM machine the words themselves run too |
| `../../a64/known` | 69 programs of 1 to 19 instructions, 1,352 runs | the registers that Dynarmic's tests expect |
| `../../a64/compiled` | 14 subjects in C++, for ARM with `-O0`, `-O2` and `-Oz`, linked with LLVM's unwinder | the same files compiled for this machine |
| here | `plant.hpp`: errors to put in. `suite.cmake` | |

## Where it ran

In CI (`legacy-arm`), on Linux (x64 and arm64) and on Windows; `compiled` on the two Linux alone. The workflow does not fetch the recordings yet, so what runs with every push are the 17 forms
of the tree. All 1,396 ran on 2026-12-29 on the three machines, recompiled, and on the arm64 one also as the words themselves, which holds the driver against
a processor. All tests of this page together run in about two seconds, `traces_all` in 0.1 to 0.4 seconds each.

| ctest, `nue_test_legacy_arm_a64_...` | What | Result |
|---|---|---|
| `traces`, `traces_status` | the 17 forms that are in the tree, 145 words: without the cumulative flags of floating point, and with them (`A64_FLOAT_STATUS`), which is other code for every number | 71,279 results, all right |
| `traces_native` | the same words on the processor of the machine. Linux on ARM alone | the same |
| `traces_all`, `_status`, `_native` | the same with every form, where a copy of VIXL is | 1,396 forms, 8,248 words, 1,728,917 results, all right |
| `traces_fault_1` to `_5` | the 17 forms with an error in the code: has to fail | fails |
| `known`, `known_status` | Dynarmic's cases | all right |
| `known_fault_2`, `_3`, `_6` | the same with an error in the code: has to fail | fails |
| `subjects_O0`, `_O2`, `_Oz` | the programs. Linux alone | the same text |

## a64/traces

VIXL's `test-simulator-aarch64.cc` runs each form of an instruction on lists of inputs, and `test/aarch64/traces` has what processors gave, 100 MB of headers. `make_traces.py` expands the macros
of that file as a compiler does, finds out which instruction, lists and results belong together, and writes one binary file. `words.py` assembles the words. `generate.cpp` gives each word to the
decoder and the emitter, without an analysis, and writes a C++ function for it. `traces.cpp` repeats what VIXL's loops do with the inputs: how they slide through the lanes of a register, what
the destination holds before, which part of the result was recorded.

| | Forms |
|---|---|
| recorded by VIXL | 1,665 |
| of the console's processor (ARMv8.0): all of them have a function, and run | 1,396 |
| not run: `sqrdmlah`, `sqrdmlsh` of ARMv8.1 | 24 |
| not run: other instructions of ARMv8.2 | 24 |
| not run: floating point of 16 bits, ARMv8.2 | 200 |
| not run: ARMv8.3 | 1 |
| not run: ARMv8.5 | 20 |

In the tree are 17 forms (`third_party/vixl/sample.bin`, 400 KB): one for each way in which the loops walk, and those in which the planted errors have to show. The others are fetched:

```
cmake -DTO=<folder> -P tests/legacy/arm/a64/traces/fetch.cmake     # by git, at the pinned commit, only what is needed
NUE_ARM_VIXL_TRACES=<folder> cmake --preset ...                    # or -DNUE_ARM_VIXL_TRACES=<folder>
```

A build without it says how many forms it skipped, in the output of `traces`. As a step of a workflow, before the one that configures (`legacy-arm.yml` does not have it yet):

```yaml
- name: VIXL's recordings for the 64-bit recompiler
  uses: actions/cache@v4
  with:
    path: build/vixl
    key: vixl-59921852720418d0c27d443167af0df387f78f4e
- shell: bash
  run: |
    to="${GITHUB_WORKSPACE//\\//}/build/vixl"
    for try in 1 2 3; do cmake "-DTO=$to" -P tests/legacy/arm/a64/traces/fetch.cmake && break; sleep 10; done
    echo "NUE_ARM_VIXL_TRACES=$to" >> "$GITHUB_ENV"
```

Integers, loads and stores, branches and system registers are not among the recordings. `a64/scalar` and the two suites below have them.

## a64/known

`make_cases.py` reads Dynarmic's `tests/A64/a64.cpp`, `fp_min_max.cpp` and `fibonacci.cpp` as text and writes `cases.inc`: the words, what is put into registers and memory, and what the
test asks afterwards. Each program becomes a function of one guest, recompiled like a game. In Dynarmic's tests every address holds its own low byte; here that holds around the first address
that a case has in a register. 72 runs are written out in those files, 1,280 come from the tables of `fp_min_max.cpp`.

| Not run | |
|---|---|
| `CNTPCT_EL0` | counts the instructions between two readings of the clock, and recompiled code does not count them |
| the endless loop with fast dispatch, `misaligned_page_table.cpp`, two tests of `test_invalidation.cpp` | about the cache and the page table of the JIT |
| `Cache Maintenance Instructions` | `dc ivac` is for the operating system alone, and what is looked at is what the JIT was told |
| `rand2` | loads and stores at any address, among 1,000 instructions of which some are of ARMv8.2; not run by Dynarmic either unless somebody asks |
| one word of `FABS` | `fabs v4.8h, v0.8h` came with ARMv8.2 |
| `fuzz_with_unicorn.cpp` (4), `verify_unicorn.cpp` (3) | beside Unicorn, which is GPL |

15 checks of where a program stopped are not made: a function returns.

## a64/compiled

Each file of `subjects/` says with `say` what it calculates. The clang of the build compiles it for this machine and for `aarch64-none-elf`; `ld.lld` links the second ones into a shared library,
as a module of the console is. `elf.cpp` reads it into a `Program` (segments, relocations, imports, the index of unwind tables, but no names of hidden functions), `nue_arm_recomp` recompiles it with its
analysis, and `process.cpp` loads it at an address of the host's choice, with stacks, thread-local variables and threads. The two texts have to be equal. A double is said as its bits.

| Subject | What | Lines |
|---|---|---|
| `integers` | arithmetic, shifts, bit fields and division in every width, with a sign and without; conditions | 19 |
| `wide` | 128 bits: carries through two and through eight registers, long products; division and shifts as host functions | 3 |
| `switches` | jump tables, dense and with holes: a small machine that runs a program, words that a switch tells apart, a machine of states | 4 |
| `numbers` | floating point: conversions, rounding, comparisons, infinities, tiny numbers, fused operations | 7 |
| `loops` | loops that the compiler makes into vector code | 9 |
| `vectors` | Advanced SIMD: permutations, masks, matrices, structures of vectors; 14 functions with instructions by name, against loops for this machine | 2 |
| `hashes` | CRC-32, CRC-32C, SHA-1, SHA-256, AES and products without carries, by the processor's instructions, against code after the standards | 19 |
| `exclusives`, `atomics` | the same source with `ldxr` and `stxr`, and with the instructions of ARMv8.1; four threads | 4 and 4 |
| `locals_of_threads` | thread-local variables of six threads, by descriptors | 4 |
| `classes` | virtual functions, several and virtual bases, pointers to members, static objects | 17 |
| `exceptions` | `throw` and `catch` by type, by base, by pointer and by copy; thrown again, nested, out of constructors, through frames of unknown size, in four threads; `dynamic_cast` | 28 |
| `calls` | arguments in registers and on the stack, results in memory, variable arguments, tail calls, two million of them without a stack | 8 |
| `programs` | sorting, packing, base64, long numbers, queens, primes, a determinant | 6 |

For the exceptions the guest brings everything with it, as the module of a game does. LLVM's unwinder (`third_party/libunwind`, release 12.0.1, unchanged) and the functions behind `throw`
(`abi/`, written here after the Itanium C++ ABI) are compiled for ARM and recompiled with the rest. The unwinder asks the host for the program headers (`dl_iterate_phdr`), reads `.eh_frame_hdr`,
`.eh_frame` and `.gcc_except_table`, walks over the guest's stack, and its last word is a `ret` into the middle of another function. libc++abi itself is not used: it wants a C++ library for the
target, which clang does not bring.

| | |
|---|---|
| Not tested | what the uncaught exception of a guest does beyond `abort`; `throw` through a host function that keeps something open; exception specifications (gone since C++17); foreign exceptions |
| Skipped | where `ld.lld` is missing or the compiler has no ARM target: the configuration says so. On Windows and macOS, because the tools of one release are not sure to be there |

## Errors on purpose

`plant.hpp` changes the generated text. Each is a test that has to fail (`WILL_FAIL`), and it ends with 0, and so fails, when the error does not show.

| | Error | Shows in |
|---|---|---|
| 1 | the upper half of a register keeps what was in it | `traces` |
| 2 | a lane with a sign is taken for one without | `traces`, `known` |
| 3 | the lane beside the one that is named | `traces`, `known` |
| 4 | a sum of products is rounded twice | `traces` |
| 5 | the overflow flag is not written | `traces` |
| 6 | the carry of `sbc` is the borrow | `known` |

`-DNUE_ARM_A64_PLANT_FAULT="1;4"` builds only some of them, `-DNUE_ARM_A64_PLANT_FAULT=` none.

## What was found

- The decoder had no row for 16 instructions, among them `sqdmlal`, `sqrshl` and the scalar `sqdmull`: Dynarmic's table does not have them. A program with one was refused although the emitter
  had it. Added (commit 69612c16).
- Nothing in the emitter, the analysis or the runtime: what differed on the way here was in the tests.
- The compiler asks for more functions of its library than division when code has to be small: shifts of 128 bits (`__ashlti3`, `__lshrti3`, `__ashrti3`) come with `-Oz`. A console's bridge
  needs them where a title imports them.

## Origins

| | |
|---|---|
| [Linaro/vixl](https://github.com/Linaro/vixl) `5992185`, BSD-3-Clause | the recordings: 17 forms in `../../a64/traces/third_party/vixl`, the others are fetched. The loops of `traces.cpp` repeat those of its test, written anew |
| [azahar-emu/dynarmic](https://github.com/azahar-emu/dynarmic) `a466015`, 0BSD | the cases of `known` |
| [llvm/llvm-project](https://github.com/llvm/llvm-project) `fed4134` (12.0.1), Apache-2.0 with LLVM's exceptions | the unwinder: `../../a64/compiled/third_party/libunwind`, 21 files as they are. Later releases have words of newer processors, which this recompiler does not take |
| [Ludwiing/nxrecomp](https://github.com/Ludwiing/nxrecomp) `ea54db8`, MIT | its `guest/*.c` were read for what they try; nothing of them is here |
