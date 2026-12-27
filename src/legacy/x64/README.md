# legacy_x64: x86-64 console code, translated to C++

The code of PlayStation 4 and Xbox One titles is x86-64 (AMD "Jaguar"). `nue_x64_recomp` translates an executable to C++ on the developer's machine; the C++ is compiled with the port for
any 64-bit processor, and no x86 code is ever run. `nue::legacy_x64` is what that C++ needs at run time.

| Target | What it is | Where it runs |
|---|---|---|
| `nue::legacy_x64` (`runtime/`, `include/nue_legacy/x64/`) | the context and the helpers of the generated code, the table of addresses, the way into the guest | in the port, every 64-bit host |
| `nue_x64_recomp` (`image/`, `analyse/`, `recomp/`) | the recompiler, with `-DNUE_WITH_LEGACY_X64=ON` | development machine |

```
 eboot.bin, *.prx, title.exe ->  image/   sections, imports, exports, relocations, unwind data        image.h
                                 analyse/ functions, blocks, jump tables, flag liveness                program.h
                                 recomp/  one file per family of instructions                          emitter.h, families.h
                              -> <name>_0000.cpp ..., <name>.h, <name>_table.cpp                       output.h
```

## Use

```
nue_x64_recomp <image> --name eboot --out code [--config eboot.toml] [--abi win64|sysv] [--jobs N] [--allow-unresolved] [--raw] [--fast]
```

In CMake, `nue_x64_recompile(<variable> <name> <image> <folder> [CONFIG file] [FILES n])` does it at build time, and `nue_x64_generated_options(<target>)` sets the compiler options the
code needs (`-ffp-contract=off -fno-strict-aliasing`, and on x86-64 the instructions of the console's processor that every PC has). The tool ends with an error, and says where, when an
instruction or a branch could not be translated; `--allow-unresolved` writes the code anyway, with a trap in each such place.

The program that links the code gives it six functions (`x64_context.h`, "given by the host program"); `NUE_PS4_HOST_PROGRAM()` of the PlayStation 4 bridge does.

### The configuration

TOML; every address is relative to the start of the image. An unknown key is an error.

| Key | |
|---|---|
| `functions` | starts the analysis does not find: `0x1000` or `{ address = 0x1000, size = 0x40 }` |
| `jump_tables` | `{ jump = , table = , count = , kind = "relative" \| "image" \| "absolute" }`: entries relative to the table, to the image, or addresses |
| `no_return`, `no_return_names` | functions that never come back, by address or by the name of the import |
| `resume_points`, `setjmp_names` | places a function can be entered at besides its start; imports whose return is one |
| `host_functions` | `{ address = , symbol = "..." }`: the port has its own version |
| `plain_memory` | functions whose memory accesses need no ordering on ARM (decompressors) |
| `flags_cross_calls`, `flags_dead_at_calls` | functions that give or take a result in the flags |
| `registers_in_locals` | the same as `--fast` (missing: it changes nothing yet) |
| `chunk_bytes`, `comments`, `emit_analysis_path`, `exact_estimates`, `allow_unresolved`, `abi`, `raw` | see `recomp/config.h` |

## How the generated code works

- One C++ function per guest function, `void name_00001040(X64Context& c)`; registers, flags and vectors are in the context, labels and `goto` inside. A call pushes the real return address
  on the guest's stack, because code reads it.
- A call through a pointer looks the address up (`x64_call`); a `switch` is recognised, and only its final jump is replaced: the code reads its own table from the image in memory.
- Flags are written by the helpers of `x64_flags.h`, each with a mask of the ones somebody reads.
- A function that execution can enter in the middle (a landing pad of a C++ exception, the return of `setjmp`) catches `X64Resume` and goes on there; the others cost nothing. A function
  that moves the stack pointer away from its own frame (the last step of an unwinder, `longjmp`) compares it before it leaves.
- Memory goes through `X64_LOAD` and `X64_STORE`: plain on x86-64, acquire and release on ARM64, where the order of the console's processor has to be asked for. Accesses through the stack
  pointer and vectors are plain (`X64_ORDERED_VECTORS` changes the last).

## Coverage

| Part | State |
|---|---|
| Integer arithmetic, moves, conditions, calls, jumps, stack | written; every form against the processor (`instructions_integer`) and in whole functions (`pipeline`) |
| `cpuid`, `rdtsc`, `syscall`, `pause`, traps, hints | written; `pipeline` |
| Packed vectors (SSE) | the beginning: fifteen instructions, one or two of each shape (`recomp/lane_ops.h`), register and memory; against the processor (`instructions_sse_packed_float`, `instructions_sse_packed_integer`) |
| Shifts, rotates, bits; string instructions; `lock`; scalar SSE, the rest of packed SSE, AVX; x87, MMX; AES, SSE4A, `mxcsr` | missing: a line in the list of problems for each |
| Images | raw pieces of code. PE and ELF: missing |
| Functions | from the image's tables and the configuration, and what direct calls and jumps reach. Unwind data: missing |
| Jump tables | those of the configuration. Search in the code: missing |
| Flag liveness | missing: every flag is computed |
| Exceptions | resume points and the check of the stack pointer: written, tested by hand-made functions. Microsoft's unwinder: missing |

## Differences from the processor

- An instruction the Jaguar does not have (AVX2, FMA, BMI2) is a problem, not silently something else.
- Undefined flags keep the value they had.
- Which NaN an operation gives when both operands are NaNs, and the sign of a new one on ARM, may differ (`CaseOptions::float_bytes` in the tests).
- `movaps` and the like do not fault on addresses that are not aligned.
- The time an instruction takes is not kept.

## Tests

`ctest -R legacy_x64`.

| Test | |
|---|---|
| `dispatch` | the run time with functions written by hand: addresses, both calling conventions, leaving through another frame, the processor's description, rounding |
| `pipeline` | a guest assembled by the test, recompiled, compiled and run: arithmetic, recursion, calls through pointers, a `switch`, `fs`, `syscall`, traps |
| `bad_code`, `missing_file`, `bad_config` | the tool refuses, and says why |
| `instructions_<family>` | each form of each instruction, from 400 random states, translated and on this machine's own processor: registers, flags, vectors and memory must agree. On ARM64 CI compares with what an x64 machine wrote down (`NUE_X64_RECORD`, `NUE_X64_RECORDED`: a folder); without that it is skipped there |

A vector instruction that does one thing per lane is a line in a table: `register_lane_ops` (`recomp/lane_ops.h`) writes its legacy form, and the AVX family its VEX form, from the same helper.

A new family of instructions: `recomp/emit_<family>.cpp`, `include/nue_legacy/x64/x64_<family>.h`, `tests/legacy/x64/instructions/cases_<family>.cpp`. `emit_integer.cpp` is the example.

What is not ours: [docs/THIRD_PARTY_X64.md](../../../docs/THIRD_PARTY_X64.md).
