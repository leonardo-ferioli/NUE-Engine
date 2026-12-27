# Scalar floats, conversions, vector moves

Written by `recomp/emit_sse_scalar.cpp` over the helpers of `include/nue_legacy/x64/x64_sse_scalar.h`. Legacy (not VEX) encodings.

| Instructions | Forms | |
|---|---|---|
| `addss subss mulss divss sqrtss minss maxss`, the same with `sd` | register, memory | the rest of the destination stays |
| `rcpss rsqrtss` | the same | the float nearest to `1/x` and `1/sqrt(x)`, on every host |
| `roundss roundsd` | the same; the four modes, and the one of MXCSR | bits 4 to 7 of the immediate do nothing |
| `cmpss cmpsd` | the same; eight predicates | bits 3 to 7 of the immediate do nothing |
| `cvtss2sd cvtsd2ss` | the same | |
| `comiss ucomiss comisd ucomisd` | the same | all six flags; only those that somebody reads |
| `cvtsi2ss cvtsi2sd` | from 32 and 64-bit registers and memory | the rest of the destination stays |
| `cvtss2si cvttss2si cvtsd2si cvttsd2si` | to 32 and 64-bit registers | `80000000` or `8000000000000000` for a NaN and for what does not fit |
| `movss movsd` | register, load, store | between registers the rest stays, a load clears it |
| `movd movq` | general register and memory of 32 and 64 bits, both ways; `movq` between vector registers | the rest becomes 0 |
| `movaps movups movapd movupd movdqa movdqu` | register, load, store | |
| `lddqu movntdqa` | load | |
| `movntps movntpd movntdq` | store | |
| `movhps movlps movhpd movlpd` | load, store | the other half stays |
| `movhlps movlhps`, `movmskps movmskpd` | registers | |

Elsewhere: the string instructions that are also called `movsd` and `cmpsd`; `movd` and `movq` with an MMX register, `movntq`, and the conversions with MMX operands (the MMX family); `movntss` and
`movntsd` of SSE4A (the system family). Missing: nothing of SSE to SSE4.1 that is scalar float or a move of whole or half registers.

## For the VEX forms

Those with a `LaneOp` (`lane_ops.h`): everything of the first five rows; `vmovaps` and its kin and `vlddqu`, `vmovntdqa` from a register or from memory (`Unary`, 16); `vmovhps vmovlps vmovhpd vmovlpd` from
memory (`Binary`, 8) and `vmovhlps vmovlhps` (`Binary`), which have a 128-bit form only. A `BinaryImm` with `memory_bytes` 4 or 8 is scalar, as `vroundss` and `vcmpss` are.
`vcmpss` and `vcmpsd` have helpers of their own, `x64_vcmpss` and `x64_vcmpsd`, that take all 32 predicates; `x64_relation<predicate>(a, b)` is the comparison alone, for packed forms.

By hand, with these helpers: stores (`x64_vstore`, `x64_store_high`); `vmovss vmovsd` between registers (`x64_movss`, `x64_movsd` on a copy of the first source); `vmovq` (`x64_movq`), `vmovd`
(`x64_set_dword`, `x64_set_qword`, `x64_low_dword`, `x64_low_qword`); `vucomiss vcomiss` (`x64_comiss`, `x64_comisd`); `vcvtsi2ss` (`x64_cvtsi2ss<int32_t>`), `vcvtss2si` (`x64_cvtss2si<uint32_t>`);
`vmovmskps` of 128 bits (`x64_movmskps`). `x64_reciprocal` and `x64_reciprocal_root` are what `rcpps` and `rsqrtps` do in each lane.

## Where it differs from the processor

| What | Here |
|---|---|
| Which NaN a sum, difference, product or quotient of two NaNs gives | the processor's answer is the first operand's; a compiler may write the operands of a sum or product in the other order, and ARM prefers a signalling NaN |
| The NaN that `0/0`, `inf - inf`, `sqrt(-1)` and the like make | negative on x86, positive on ARM |
| `rcpss`, `rsqrtss` | the processor's own tables give about 12 bits. A title that depends on the exact bits of them will see others; the tables of the console's processor are not public |
| Exception flags of MXCSR (inexact, invalid, ...) | not recorded, so `ucomiss` and `comiss` are the same, and so are the signalling and quiet predicates of VEX |
| Subnormal numbers with DAZ or FTZ set (PlayStation 4 starts its threads with both) | on x86-64 as on the processor. On ARM64 one bit stands for both; `minss` and `maxss` give back a subnormal operand unchanged, where the processor gives 0; and a result just below the smallest normal number that would round up to it becomes 0 |
| Alignment | never checked: `movaps` and the like do not fault |
| `movntps` and its kin, `movntdqa` | ordinary accesses, without the weaker order |
| Order between threads | vector accesses are plain, as `x64_memory.h` says, so a float handed to another thread by a lone `movss` or `movsd` is not released on ARM64 (`X64_ORDERED_VECTORS` changes it) |
| Constants | the compiler may compute an operation on two constants itself, and rounds to nearest |

## Rounding

Arithmetic, `cvtss2si`, `cvtsd2si`, `cvtsd2ss`, the conversions from integers and `roundss` with bit 2 set follow the mode of the host, which `x64::apply_mxcsr` sets.

Whether `rsqrtss` is right to the last bit: `float(1.0 / sqrt(double(x)))` rounds twice. All 2^24 mantissas of an even and an odd exponent were tried outside of this repository; the double nearest to the
middle between two floats is one unit away from it, and exact arithmetic says that it falls on the right side.

## Tests

`nue_test_legacy_x64_instructions_sse_scalar`: every instruction above against the processor, on ARM64 against what one wrote down. Register, memory at its own alignment and away from it, the
destination as its own source, all sixteen registers for `addss`, `mulsd` and the moves; all predicates; the immediates 0 to 15 of the roundings; the second encodings between registers. All 256 bits of
all registers are compared: to the bit for the moves, `min`, `max`, `cmp`, the roundings, the conversions; any NaN for any NaN in sums, products, quotients and roots; `rcpss` and `rsqrtss` to 11 bits.

Not tested here, because the cases always run with MXCSR at `1F80`: other rounding modes and flushing. Nor unaligned `movaps`, at which the judge would stop.
Not run by CI: `roundss`, `sqrtss` and the conversions to integers through simde or the C++ library alone, for a processor that is neither x86-64 with SSE4.1 nor ARM64.

## simde

Used for what it does right on both (whole-register loads and stores, `move_ss`, `movehl`, `movemask`, conversions of integers). The copy in this tree (`src/legacy/x360/third_party/simde`) is wrong in
these, which this family needs and therefore writes itself; the packed families meet the same ones:

| | |
|---|---|
| `cmpnlt cmpnle cmpnge cmpngt` | are `cmpge` and so on: false for a NaN instead of true. `ss` and `ps` on x86-64 too, `sd` and `pd` elsewhere |
| `round_pd`, `round_sd` to nearest on ARM64 | halves go away from zero (`vrndaq_f64`), not to even |
| `cvtss_si64`, `cvtsd_si64` off x86-64 | halves away from zero, whatever the mode; no answer for what does not fit |
| `cvttss_si64`, `cvttsd_si64` off x86-64, `cvttss_si64` also on Windows | a plain cast: undefined for a NaN and for what does not fit |
| `cvttsd_si32` off x86-64 | `80000000` for 2147483647.0, which fits |

The semantics are those of the AMD64 manual, volumes 1 and 4, and the Intel manual, volume 2. Read to settle doubts, no code taken: blink `blink/ssemov.c`, `blink/ssefloat.c` (ISC).
