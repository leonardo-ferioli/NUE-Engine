# MMX

Written by `recomp/emit_mmx.cpp` over the helpers of `include/nue_legacy/x64/x64_mmx.h`. The registers are those of the x87 unit: `mm3` is the first eight bytes of `X64Context::st[3]`, whatever the top
of the stack is (`x64_x87.h` says what every byte means). 88 mnemonics: all that Zydis knows with an MMX register, and `emms`.

| Instructions | Forms | |
|---|---|---|
| `pand pandn por pxor`, `paddb paddw paddd paddq`, `psubb psubw psubd psubq` | register, 8 bytes of memory | |
| `paddsb paddsw paddusb paddusw`, `psubsb psubsw psubusb psubusw` | the same | stop at the limits |
| `phaddw phaddd phaddsw`, `phsubw phsubd phsubsw`, `pavgb pavgw`, `psadbw` | the same | |
| `pabsb pabsw pabsd`, `psignb psignw psignd` | the same | |
| `pmullw pmulhw pmulhuw pmulhrsw pmuludq pmaddwd pmaddubsw` | the same | |
| `pcmpeqb pcmpeqw pcmpeqd`, `pcmpgtb pcmpgtw pcmpgtd`, `pminub pminsw pmaxub pmaxsw` | the same | |
| `psllw pslld psllq`, `psrlw psrld psrlq`, `psraw psrad` | count in a register, in 8 bytes of memory, or immediate | all 64 bits count; beyond the width: 0, or copies of the sign |
| `pshufb`, `pshufw`, `palignr` | register, 8 bytes of memory; all immediates | |
| `punpcklbw punpcklwd punpckldq` | register, 4 bytes of memory | |
| `punpckhbw punpckhwd punpckhdq`, `packsswb packssdw packuswb` | register, 8 bytes of memory | |
| `pextrw`, `pmovmskb` | to a general register, whose other bits become 0 | |
| `pinsrw` | from a general register or 2 bytes of memory | |
| `movd movq` | between MMX registers, from and to general registers and memory; every encoding | `movd` puts zeros above |
| `movntq`, `maskmovq` | to memory; the second to `rdi` | |
| `movq2dq movdq2q` | registers | |
| `cvtpi2ps cvtpi2pd`, `cvtps2pi cvttps2pi cvtpd2pi cvttpd2pi` | register, memory | round as the packed conversions of `sse_packed_float.md` do |
| `emms` | | |

Missing: nothing that the console's processor has. `femms` and the rest of 3DNow! are not on it, and are reported as not translated.

## How

An instruction is the 128-bit one on half the width. What differs is where the 64 bits go, and that is the first word of each line of the table in `emit_mmx.cpp`:

| | | |
|---|---|---|
| `each` | the lower half in, the lower half out | nearly all |
| `joined` | both operands in one register, first the destination | the packs, `phaddw` and its kin |
| `upper` | the lower halves in, the upper half out | `punpckhbw` and its kin, from the helper of `punpcklbw` |
| `twice` | the destination in both halves | `pshufb`, which ignores bit 3 of an index |

Whatever is written to a register gets the exponent field FFFF with it. Every instruction, one that only reads a register too, marks all eight registers as in use and sets the top of the stack to 0;
`emms` marks them as empty. `cvtpi2ps` and `cvtpi2pd` from memory touch no MMX register and leave the unit alone. For `cvtpi2ps` that is what the AMD processors of CI answered (EPYC 9V74 and 9V45), and the
console's is AMD's too; Intel's manual (volume 2) says that this one changes the state all the same.

Nothing of the host's MMX is used: simde's `mmx.h` is included by its other headers, and none of its functions is called.

## Where it differs from the processor

| What | Here |
|---|---|
| An x87 exception that waits and is not masked | the processor stops at the next MMX instruction to report it. Here nothing stops, as `x87.md` says |
| `movntq`, `maskmovq` | ordinary writes, without the weaker order and without emptying the cache. With no byte chosen `maskmovq` does not touch the memory, where a processor may still fault for the page |
| Order between threads | memory is read and written as by an instruction on general registers: acquire and release on ARM64, and 8 aligned bytes in one piece, which 32-bit code uses `movq` for. `movntq` and `maskmovq` are plain |

## Tests

`nue_test_legacy_x64_instructions_mmx`: every instruction above against the processor, on ARM64 against what one wrote down. Register, memory at its own alignment and away from it, on the stack, with an index;
the destination as its own source; all eight registers for the shifts, the moves, the conversions, `pcmpeqd`, `paddb` and `maskmovq`; the immediates around the edges of each shift, ten of `pshufw`, fourteen
of `palignr`; the encodings an assembler does not choose. Compared to the bit: registers, flags, vectors, memory, and the whole x87 unit, which starts with any top of the stack and any tags.

The program that lists the cases also gives every encoding with an MMX register to the tool, and stops the build if one is not translated, or if one of 3DNow! is.

Not tested: `pmaddwd` with four factors of -32768, which the random states hardly make; `maskmovq` with a prefix for `fs`, `gs` or an address of 32 bits, which the cases cannot have; rounding modes other than to
nearest, since the cases always run with MXCSR at `1F80`. `run_cases.cpp` takes both answers of a processor for `cvtpi2ps` from memory, that of AMD and that of Intel's manual; no Intel processor has been asked yet.
