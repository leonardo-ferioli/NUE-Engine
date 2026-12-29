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
code needs (`-ffp-contract=off -fno-strict-aliasing`, and on x86-64 the instructions of the console's processor that every PC has). An image with more than `chunk_bytes` of code gives more
than one file, and `FILES` has to say how many.

The tool ends with an error, and says where, when an instruction or a branch could not be translated; the first ten of them come with the instructions that lead there, which is what one needs to
write the line of the configuration that solves it. `--allow-unresolved` writes the code anyway, with a trap in each such place. The last line says how much there was:
`eboot: 154 functions, 8878 instructions, 0 problems; 36 KB of code are 888 KB of C++`.

A title's modules are images of their own: one run and one table for each, and calls between them go through their imports.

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
| `registers_in_locals` | the same as `--fast`: registers and flags in C++ variables, and in the context only where somebody else can see them (`recomp/notes/speed.md`) |
| `emit_analysis_path` | writes what the analysis found, guesses marked, as a file that `--config` takes back |
| `chunk_bytes`, `comments`, `allow_unresolved`, `abi`, `raw` | see `recomp/config.h` |

## How the generated code works

- One C++ function per guest function, `void name_00001040(X64Context& c)`; registers, flags and vectors are in the context, labels and `goto` inside. A call pushes the real return address
  on the guest's stack, because code reads it. With `--fast` a function works on variables of its own and stores them before a call, a return or a trap.
- A call through a pointer looks the address up (`x64_call`); a `switch` is recognised, and only its final jump is replaced: the code reads its own table from the image in memory.
- Flags are written by the helpers of `x64_flags.h`, each with a mask of the ones somebody reads. Who reads them is followed through the function, and through direct calls.
- A function that execution can enter in the middle (a landing pad of a C++ exception, the return of `setjmp`) catches `X64Resume` and goes on there; the others cost nothing. A function
  that moves the stack pointer away from its own frame (the last step of an unwinder, `longjmp`) compares it before it leaves.
- Memory goes through `X64_LOAD` and `X64_STORE`: plain on x86-64, acquire and release on ARM64, where the order of the console's processor has to be asked for. Accesses through the stack
  pointer and vectors are plain (`X64_ORDERED_VECTORS` changes the last).

## Coverage

What the console's processor has, by family. Each has its notes in `recomp/notes/`, with every form, what is missing and where the answer differs from the processor's. "Cases" are the forms that
are compared with a processor, 400 random states each: 14,118 in all, none wrong (CI run 52449065858, on processors of AMD and of Intel).

On ARM64 the same run compared 100 states of each with what an x64 machine had written down. That was one of Intel's, which has no SSE4A: those 267 cases of the system family were not compared
there. Which machine writes them down is GitHub's choice.

| Family | What is there | Missing | Cases |
|---|---|---|---|
| Integers, control flow (`emit_integer`, `emit_control`) | arithmetic, moves, conditions, calls, jumps, the stack | nothing known | 654 |
| Bits ([notes](recomp/notes/bits.md)) | shifts, rotates, bit tests and searches, `popcnt lzcnt tzcnt`, BMI1, `crc32` | nothing | 1140 |
| Strings, atomics ([notes](recomp/notes/memory_ops.md)) | `movs stos lods cmps scas` with their prefixes; everything with `lock`, `xchg`, `cmpxchg16b` | on ARM64, a locked operand across a boundary of 16 bytes is atomic only against its own kind | 62 and 373 |
| Scalar floats, vector moves ([notes](recomp/notes/sse_scalar.md)) | SSE to SSE4.1 | nothing | 824 |
| Packed floats ([notes](recomp/notes/sse_packed_float.md)) | SSE to SSE4.1 | nothing | 1069 |
| Packed integers ([notes](recomp/notes/sse_packed_integer.md)) | SSE2 to SSE4.2, 118 mnemonics | nothing | 1570 |
| AVX, half floats ([notes](recomp/notes/avx.md)) | all 255 mnemonics of AVX and F16C, seven of them in the system family; the build of the tests counts them | nothing | 3249 and 1357 |
| MMX ([notes](recomp/notes/mmx.md)) | 88 mnemonics | nothing | 1162 |
| x87 ([notes](recomp/notes/x87.md)) | in the 80-bit format, exact to the last bit | `fsin` and its kin are near (about 2^-51); an unmasked exception does not interrupt | 313 |
| System ([notes](recomp/notes/system.md)) | MXCSR, `fxsave` and `xsave`, AES, `pclmulqdq`, the string compares of SSE4.2, SSE4A, `cpuid`, `rdtsc`, `syscall`, fences | nothing | 2345 |

AVX2, FMA, BMI2, TBM and 3DNow! are not on the console: each such instruction is a line in the list of problems.

| Part | What is there | Missing |
|---|---|---|
| PE ([notes](image/notes/pe.md)) | sections, exports, imports, relocations, `.pdata`, the tables of `__CxxFrameHandler`, `2`, `3`, `4` and `__C_specific_handler` | an image that Microsoft's compiler or the console's SDK made has not been read |
| ELF, SELF ([notes](image/notes/elf.md)) | segments, the console's dynamic table, symbols, relocations, `.eh_frame`, landing pads | an encrypted or compressed SELF is refused, and the error says which it is. No file of the console has been read |
| Analysis ([notes](analyse/README.md)) | functions, jump tables, calls that do not come back, functions that only a pointer names, the flags that somebody reads | tables with entries of 8 or 16 bits stay jumps that are looked up at run time; a table whose length nothing proves is read until something else begins, which can be too far (`jump_tables` settles it); `setjmp` through a register is seen, a function that never returns called that way is not |
| Exceptions, Windows ([notes](runtime/notes/msvc_exceptions.md)) | Microsoft's unwinder: unwind codes 1 and 2, C++ exceptions of both generations, `__try`, filters, `__finally` | faults of the processor do not become exceptions; unwind codes 3; `_local_unwind` |
| Exceptions, PlayStation 4 | landing pads are ways into a function, and an unwinder in guest code works by itself: it moves the stack pointer, and the function that owns the frame goes on | an unwinder for titles whose own is in a system module: that is the console layer's |

## How large, and how fast

From the C and C++ programs of `tests/legacy/x64/programs`: loops, switches, structures, 128-bit numbers, vectors, `long double`, text, atomics, copies. A test and not a benchmark, on shared
machines of GitHub that change from run to run. CI run 52449065858.

**Size.** With comments, the C++ is about 25 times as large as the machine code, and 10 to 13 % more with `--fast`. Compiled again it is from three to six times the machine code:

| | Machine code | C++ | Windows x64 | Linux x64 | Linux ARM64 |
|---|---|---|---|---|---|
| Windows, `-O2` | 36 KB, 154 functions | 0.9 MB | 107 KB | 103 KB | 128 KB |
| PlayStation 4, `-O2` | 40 KB, 137 functions | 1.0 MB | 164 KB | 151 KB | 178 KB |
| Windows, `-O0` | 40 KB, 197 functions | 0.9 MB | 124 KB | 119 KB | 136 KB |
| PlayStation 4, `-O0` | 51 KB, 197 functions | 1.3 MB | 208 KB | 198 KB | 317 KB |

With `--fast` that is between 2 % larger and 7 % smaller on x64, and 5 to 20 % smaller on ARM64. The table of functions and the image itself come on top. The analysis of 60 MB of synthetic code, done
twice, takes 9 to 26 seconds (`analyse/README.md`). How long a compiler takes over the C++ of a whole title has not been measured.

**Speed.** The time of the recompiled program, by the time of the same source compiled for the machine itself with `-O2`; in brackets with `--fast`. The shortest of three runs:

| `compute` | Windows x64 | Linux x64 | Linux ARM64 |
|---|---|---|---|
| Windows, `-O2` | 1.25 (1.16) | 1.38 (1.25) | 2.74 (1.38) |
| Windows, `-O2` with AVX | 1.19 (1.13) | 1.32 (1.22) | 2.79 (1.41) |
| PlayStation 4, `-O2` | 1.28 (1.17) | 1.34 (1.24) | 3.10 (1.46) |
| Windows, `-O0` | 2.88 (2.60) | 2.93 (2.53) | 6.01 (5.15) |
| PlayStation 4, `-O0` | 3.03 (2.71) | 3.01 (2.60) | 10.63 (8.37) |

Another run (52447900225), on other processors, gave 1.85 (1.61) and 1.93 (1.65) for the last two rows on Linux x64, and up to 0.2 more or less for the first three rows. Single loops are in
`recomp/notes/speed.md`: an integer loop is three times as fast with `--fast` on x64, and code that does little but call gains nothing.

On ARM64 `--fast` halves the time of optimised code. What the order of memory costs there depends on the code: the integer loop is four times as fast again when `plain_memory` names it. The likely
reason for the last row, not measured: the locals of that code are reached through `rbp`, and only accesses through `rsp` are known to be the thread's own.

| C++ exceptions, 16 lines of `cxx` | Windows x64 | Linux x64 | Linux ARM64 |
|---|---|---|---|
| Windows, `-O2`: the run time's unwinder | 2.5 (2.5) | 3.4 (3.4) | 2.9 (2.9) |
| PlayStation 4, `-O2`: an unwinder that is guest code | 5.6 (5.2) | 6.5 (5.7) | 9.5 (7.6) |

`longjmp` is an exception of the host, thrown again by every function on the way that can be entered in the middle: 50 to 80 microseconds for the whole of `jumps`, where Linux itself needs one or
two. A title that uses it often in every frame will show it.

## Differences from the processor

- An instruction the Jaguar does not have is a problem, not silently something else.
- Undefined flags mostly keep the value they had. Where processors of AMD and Intel differ, it is AMD's answer that was looked for.
- Which NaN an operation gives when both operands are NaNs, and the sign of a new one on ARM, may differ (`CaseOptions::float_bytes` in the tests).
- `rcpps`, `rsqrtps` and their scalar forms give the nearest float; the processor's own tables, right to about 12 bits, are not public.
- The exception flags of MXCSR are never set, and exceptions that a program unmasks do not interrupt it, on the x87 unit neither.
- `movaps` and the like do not fault on addresses that are not aligned.
- Vector accesses have no order between threads on ARM64 (`X64_ORDERED_VECTORS` gives it back).
- After a host fault in the middle of a function that was translated with `--fast`, the context has older values of some registers.
- The time an instruction takes is not kept.

## Tests

`ctest -R legacy_x64`. All on Windows and Linux x64 and Linux ARM64; on Android the run time is only compiled.

| Test | |
|---|---|
| `dispatch` | the run time with functions written by hand: addresses, both calling conventions, leaving through another frame, the processor's description, rounding |
| `bits`, `atomic`, `x87`, `system` | the helpers of those families by themselves: against models, published examples, several threads |
| `unwind_msvc` | Microsoft's exceptions with images and tables that the test writes; on Windows also against the system's own unwinder |
| `image_pe`, `image_elf`, `analyse`, `liveness` | the parts of the tool, with images and code that the tests write, damaged ones among them |
| `pipeline` | a guest assembled by the test, recompiled, compiled and run: arithmetic, recursion, calls through pointers, a `switch`, `fs`, `syscall`, traps |
| `bad_code`, `missing_file`, `bad_config` | the tool refuses, and says why |
| `instructions_<family>` | each form of each instruction, from 400 random states, translated and on this machine's own processor: registers, flags, vectors and memory must agree. On ARM64 CI compares with what an x64 machine wrote down (`NUE_X64_RECORD`, `NUE_X64_RECORDED`: a folder); without that it is skipped there |
| `fast_<family>`, `fast_pipeline`, `fast_sequences`, `fast_text`, `fast_benchmark` | the same with `--fast`, and 500 random functions by both translations |
| `programs_<variant>_<part>` | below |
| `programs_xone_<program>` | the programs of `tests/legacy/xone/title`, recompiled and run on the Xbox One layer when it is built too (`NUE_WITH_LEGACY_XONE`): what they print is what Windows printed |

### Programs that a compiler made

`tests/legacy/x64/programs` needs clang, `lld-link` and `ld.lld`, and no SDK; without them it is left out with a message, and in CI that is an error. The same C and C++ is compiled for this machine,
for Windows (`win64_O0`, `win64_O2`, and `win64_jaguar` with AVX) and for PlayStation 4 (`ps4_O0`, `ps4_O2`). The five for consoles are linked, recompiled, compiled and run, with and without `--fast`,
and what each reports has to be what this machine's own program reports.

| Part | |
|---|---|
| `compute` | loops, switches, structures by value, function pointers, 64 and 128-bit numbers, floats, vectors, text, atomics, copies |
| `long_double` | PlayStation 4 only, where it has 80 bits: against numbers that `long_double.py` calculated |
| `jumps` | `setjmp` and `longjmp`: out of deep calls, several times to one place, out of a loop, through a pointer |
| `cxx` | throw and catch over frames, by value, reference, base and pointer, rethrown, destructors on the way, half-made objects; for Windows also through a function of the host. For PlayStation 4 with an unwinder and a C++ run time of its own in guest code (`unwinder.cpp`, `cxx_runtime.cpp`) |

What they do not cover: code by Microsoft's compiler or the console's SDK, since both dialects are clang's; anything the size of a title; threads. The unwinder of the PlayStation 4 programs does what
they need and no more: no DWARF expressions, no signal frames, one image, one thread, no exception through a function of the host, no `throw(...)` lists.

## Adding to it

A vector instruction that does one thing per lane is a line in a table: `register_lane_ops` (`recomp/lane_ops.h`) writes its legacy form, and the AVX family its VEX form, from the same helper.

A new family of instructions: `recomp/emit_<family>.cpp`, `include/nue_legacy/x64/x64_<family>.h`, `tests/legacy/x64/instructions/cases_<family>.cpp`. `emit_integer.cpp` is the example.

What is not ours: [docs/THIRD_PARTY_X64.md](../../../docs/THIRD_PARTY_X64.md).
