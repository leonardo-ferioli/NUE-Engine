# System: MXCSR, saved state, AES, carry-less product, string compares, SSE4A

Written by `recomp/emit_system.cpp` over the helpers of `include/nue_legacy/x64/x64_system.h`. What is too large to inline is in the run time: `runtime/save_state.cpp`, `aes.cpp`, `clmul.cpp`,
`compare_strings.cpp`.

| Instructions | Forms | |
|---|---|---|
| `ldmxcsr stmxcsr`, `vldmxcsr vstmxcsr` | memory | rounding, DAZ and FTZ of the host change with it |
| `fxsave fxrstor xsave xrstor xsaveopt`, each also with `64` | memory | x87 unit, `xmm`, `ymm`, MXCSR; the image is that of the processor |
| `aesenc aesenclast aesdec aesdeclast aesimc aeskeygenassist` | register, 16 bytes of memory; VEX.128 | all constants |
| `pclmulqdq` | the same | all four halves; the other bits of the immediate mean nothing |
| `pcmpestri pcmpestrm pcmpistri pcmpistrm` | the same; lengths of 32 bits, and of 64 with the bit W | all 256 immediates (bit 7 means nothing), all six flags |
| `extrq insertq` | by immediates and by a register | |
| `movntss movntsd` | memory | stores |
| `cpuid xgetbv rdtsc rdtscp syscall` | | the answers are the console's: `x64::cpuid_jaguar` and the host program |
| `mfence`; `lfence sfence clflush`, the prefetches, `nop`, `endbr64`, `pause` | | a full fence; nothing; a hint that the run time counts |
| `int3`, `int n` (Windows' `0x29` and `0x2C` among them), `ud0 ud1 ud2`, `hlt` | | `x64_trap` with the name of the instruction |

## Missing

Nothing of these sets that the console's processor has. `vaes*` and `vpclmulqdq` of 256 bits, `xsavec`, `clflushopt` and `clwb` came later and are reported as not translated.

`cpuid` does not say that `xsaveopt` is there (leaf `0xD`, sub-leaf 1, answers 0), so a program that asks uses `xsave`.

## Rounding

`x64_ldmxcsr` puts the value into `X64Context::mxcsr` and gives its rounding, FTZ and DAZ to the host (`x64::apply_mxcsr`), on which all arithmetic of generated code runs. The compiler does not know
that a call can change what a division gives, and moves divisions across it. So the generated line has an `x64_mode_barrier` before and after: to the compiler it is assembly that reads and writes the
context. Whatever was calculated before is stored before, and what comes after starts from memory. An empty assembly line with `"memory"` alone would not do: generated functions declare the context
`restrict`, and the compiler may take that as a promise that such a line does not touch it, so the context is an operand. `fxrstor` and `xrstor`, which load MXCSR too, have the same.

This rests on the values being in the context. Code that keeps vectors in local variables (`--fast`, package x64-speed) has to store them before these three instructions and load them after.

An operation on two constants is still the compiler's, and rounds to nearest (`sse_scalar.md`).

## The images

As AMD's processors write them (one of family 17h was looked at byte by byte):

- `fxsave` writes 416 bytes and leaves the last 96 alone. The valid bits of MXCSR are `2FFFF`.
- `xsave` writes the parts that `edx:eax` asks for and changes only their bits in the header. MXCSR goes with either part of the vectors. The bits of `xmm` and `ymm` are always set, also when all
  registers are 0. That of the x87 unit is clear when the unit is as `fninit` leaves it and all eight registers are 0; `xsave` writes that part all the same, `xsaveopt` does not.
- `xrstor` puts a part that is asked for and not in the image back to its start, and takes MXCSR from the image whenever one of the parts of the vectors is asked for.
- What the processor refuses is a trap here, before anything is loaded: a bit of MXCSR that does not exist, a part that does not exist, the compact format.

## Speed

The run time asks the host's processor once, when the program starts, whether it has AES and the carry-less product (`x64_host_crypto`), and then uses its instructions, on x86-64 and on ARM64, whatever the
compiler was told to build for. Without them: a table of 256 words per direction for AES, four bits at a time for the product. The string compares are the processor's own where the generated code is
compiled for SSE4.2, which `nue_x64_generated_options` asks for on x86-64 (`X64_PORTABLE_STRINGS` turns it off); on ARM64 they are loops over the elements, a call each. Nothing was measured.

## Where it differs from the processor

| What | Here |
|---|---|
| The sticky exception flags of MXCSR | `stmxcsr` gives back those that were last loaded. Arithmetic sets none |
| An exception that MXCSR does not mask | nothing stops the program |
| Last instruction, opcode and operand of the x87 unit in the images | 0. AMD's processors keep them only while an exception waits |
| `xsaveopt` | writes every part that is in use, also when it has not changed since `xrstor` read it: the processor may leave that out |
| Alignment | never checked: 16 bytes for `fxsave`, 64 for `xsave`, 16 for the legacy forms of AES and `pclmulqdq` |
| `extrq insertq`, bits 64 to 127 of the result, and fields that reach past bit 63 | AMD's manual leaves both open. Here the bits are 0 and the field is cut off, as on the processors that were asked (family 17h) and in FEX's tests; nobody asked the console's |
| `movntss movntsd` | ordinary stores, without the weaker order |
| AES without the host's instructions | reads tables by secret bytes, which the processor does not: whoever shares the machine could learn something from the time it takes |

## Tests

`nue_test_legacy_x64_instructions_system`: each instruction of the first table but the state savers and those whose answer is the console's, against the processor, on ARM64 against what one wrote down.
All 256 immediates of the four string compares; register, memory at any address where that is allowed, the destination as its own source, `xmm0` as a source of what writes it; the edges of the fields of
SSE4A (left out where the processor has no SSE4A: Intel's); MXCSR with any value. The program that lists the cases also gives every encoding of these sets to the tool, and stops the build if one is not
translated, if one that is not on the console is, if a trap is not one, or if the tool writes other code for the function with three roundings than the one that `test_system.cpp` runs.

`nue_test_legacy_x64_system`, on every host: AES against the vectors of FIPS 197 (keys of 128, 192 and 256 bits, there and back), the product against Intel's example and a loop over the bits, both with the
host's instructions and without; the fields of SSE4A bit by bit; the string compares with strings that match and end, against the processor on x86-64 and against one number for all answers everywhere;
three divisions with two `ldmxcsr` between them, once through the run time and once with the change of rounding inlined, where only the barriers hold; FTZ; the images of `fxsave` and `xsave` byte by byte, there and back, and, on x86-64, through the processor, which loads ours and writes its own.

On ARM64 the cases of SSE4A are compared only when the machine that wrote the answers down was AMD's; CI's are of both makers. The other test has SSE4A everywhere.

Not tested: `X64_MEM_BASE` with these instructions; the detection of AES on Windows for ARM64 and on Apple's processors.

The semantics are those of the Intel manual (volume 1, chapter 13; volume 2), the AMD64 manual (volumes 3 to 5) and FIPS 197. Read to settle a doubt, no code taken: box64 `src/emu/x64compstrings.c` (MIT),
Recomp-Framework `tests/pcmpstr_test.c` (MIT; which strings to try), FEX `unittests/ASM/SSE4a` (MIT). A model of all of it in Python was compared with a processor before the constants of the tests were taken
from it.
