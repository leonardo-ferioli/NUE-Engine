# Shifts, rotates, bit tests, counts, BMI1, crc32

Written by `recomp/emit_bits.cpp` over the helpers of `include/nue_legacy/x64/x64_bits.h`.

| Instructions | Forms | Flags |
|---|---|---|
| `shl shr sar` | 8 to 64 bits, `ah ch dh bh`, memory; count by immediate, by `cl`, or the short form for 1; also the second encoding of `shl` (`/6`) | CF, ZF, SF, PF, OF; none for a count that is 0 after masking |
| `rol ror rcl rcr` | the same | CF and OF only |
| `shld shrd` | 16 to 64 bits, register or memory; immediate or `cl` | as the shifts |
| `bt bts btr btc` | 16 to 64 bits; offset by immediate or in a register. With memory and a register the offset has a sign and reaches the whole string of bits around the address | CF |
| `bsf bsr` | 16 to 64 bits, register or memory | ZF |
| `popcnt lzcnt tzcnt` | the same | `popcnt`: all six; the others CF and ZF |
| `andn bextr blsi blsmsk blsr` | 32 and 64 bits, last source in memory (`bextr`: the first) | CF, OF, ZF, SF; `bextr` not SF |
| `crc32` | 8 to 64 bits, into a 32 or 64-bit register | none |

Elsewhere: `lock bts`, `lock btr`, `lock btc` are the atomic family's, `bswap` and `movbe` the integer family's. Not translated, so a line in the list of problems: `bextr` with an immediate
(TBM) and BMI2, which the console's processor does not have.

## Where it differs from the processor

| What | Here |
|---|---|
| OF of a shift or a rotate by more than 1 (undefined) | computed as for a count of 1, which is what AMD's processors do; Intel's take it from the operand before the shift |
| AF of the shifts, CF PF AF SF OF of `bsf` and `bsr`, PF AF SF OF of `lzcnt` and `tzcnt`, AF and PF of BMI1, SF of `bextr` (undefined) | left as they were |
| `shld` and `shrd` with 16-bit operands and a count above 16 (undefined) | the source comes in twice and CF is 0. CI's machines gave two answers in one run: this one from those that set AF, which AMD's do, and from the others the destination once more behind the source. OF is not followed there |
| `bsf` and `bsr` of 0 | the destination keeps its 64 bits, also with 32-bit operands. AMD documents it; some old Intel processors clear the upper half |
| Bit tests of memory through the stack pointer | an ordered access on ARM, where the other instructions use a plain one: correct, a little slower |

For the liveness of flags: a shift or a rotate writes its flags only if the masked count is not 0. With `cl` that is not known, and with an immediate it can be 0 too (`shl eax, 32`), so
such an instruction does not end the life of the flags before it. `rcl` and `rcr` read CF.

## Tests

| Test | |
|---|---|
| `nue_test_legacy_x64_bits` | every helper at every width against models that go one bit at a time: all 256 counts, each flag read alone and none read, bit offsets on both sides of the address, `crc32` against the examples of RFC 3720 |
| `nue_test_legacy_x64_instructions_bits` | every form above against the processor. Immediate counts of 0 and 1 compare the flags that the decoder calls undefined; `bt [m16], r16` takes any offset. Not compared: AF of the shifts, and OF where the count is not known to be 0 or 1 |

Covered by the first test only: a bit offset in a 32 or 64-bit register that leaves the operand, because a random one would leave the memory of the second; and the 16-bit `shld` and `shrd`
by `cl`, because a random count is above 16 half of the time and processors differ there.

`crc32` has three bodies: a table, the instruction of x86-64 (what generated code uses there) and the one of ARM64 where the compiler may use it, as for Apple's processors. CI runs the
first two; the third is only written. So is a bit test with an offset in a register whose address is relative to `fs` or `gs` or has 32 bits: the cases cannot have such an operand.

The semantics are those of the AMD64 manual, volume 3. What processors do where it says nothing was read in box64 (`src/emu/x64primop.c`, `src/emu/x64emu.c`), in the regression tests of FEX
(`unittests/ASM/FEX_bugs`) and in the answers of CI's machines; no code was taken.
