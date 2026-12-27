# Packed floats and doubles, SSE to SSE4.1

Written by `recomp/emit_sse_packed_float.cpp` over the helpers of `include/nue_legacy/x64/x64_sse_packed_float.h`. Legacy (not VEX) encodings.

| Instructions | Forms | |
|---|---|---|
| `andps andnps orps xorps`, the same with `pd` | register, 16 bytes of memory | one helper for both: the bits are the same |
| `addps subps mulps divps sqrtps`, the same with `pd` | the same | |
| `minps maxps minpd maxpd` | the same | `a < b ? a : b` in each lane: the second operand if either is a NaN or both are zeros |
| `haddps hsubps addsubps`, the same with `pd` | the same | |
| `dpps dppd` | the same; all immediates | products left out count as +0, the sum goes in pairs |
| `cmpps cmppd` | the same; eight predicates | bits 3 to 7 of the immediate do nothing |
| `roundps roundpd` | the same; the four modes, and the one of MXCSR | |
| `rcpps rsqrtps` | the same | the float nearest to `1/x` and `1/sqrt(x)`, on every host: the bits of `rcpss` and `rsqrtss` |
| `shufps shufpd`, `unpcklps unpckhps unpcklpd unpckhpd`, `movshdup movsldup` | the same | |
| `movddup` | register, 8 bytes of memory | |
| `blendps blendpd` | register, 16 bytes of memory | |
| `blendvps blendvpd` | the same | the mask is the signs of `xmm0`, which may be the destination too |
| `insertps` | register, 4 bytes of memory | from memory, bits 6 and 7 of the immediate do nothing |
| `extractps` | to a 32 or 64-bit register, to 4 bytes of memory | |
| `cvtdq2ps cvtps2dq cvttps2dq` | register, 16 bytes of memory | `80000000` for a NaN and for what does not fit |
| `cvtdq2pd cvtps2pd` | register, 8 bytes of memory | |
| `cvtpd2dq cvttpd2dq cvtpd2ps` | register, 16 bytes of memory | the upper half of the 128 bits becomes 0 |

Missing: nothing of SSE to SSE4.1 that is packed floats or doubles. Elsewhere, of the same sets: `movaps movups movapd movupd movntps movntpd movhps movlps movhpd movlpd movhlps movlhps movmskps movmskpd`
and all that is scalar (`sse_scalar.md`); the conversions with an MMX operand, `cvtpi2ps cvtps2pi cvttps2pi cvtpi2pd cvtpd2pi cvttpd2pi` (the MMX family); packed integers (`emit_sse_packed_integer.cpp`).

## For the VEX forms

With a `LaneOp` (`lane_ops.h`): all but the last three rows and what follows. `lane_op_of_vex` has them.

- `vshufpd`, `vblendps` and `vblendpd` of 256 bits have bits of the immediate for the upper half: it gets `imm >> upper_shift`. All others, `vdpps`, `vshufps`, `vroundps` and `vcmpps` among them, use the
  same immediate for both.
- `vmovddup` says `memory_bytes` 8, which is its form of 128 bits; that of 256 reads 32 bytes and doubles the first element of each half. `vdppd` has no form of 256 bits.
- `vcmpps` and `vcmppd` have helpers of their own, `x64_vcmpps` and `x64_vcmppd`, that take all 32 predicates. `x64_lanes_relation<predicate>(a, b)` is the comparison alone.

By hand, with these helpers:

| | 128 bits | 256 bits |
|---|---|---|
| `vcvtdq2pd vcvtps2pd` | `x64_cvtdq2pd`, `x64_cvtps2pd` | the same on the lower 8 bytes and on the 8 above them |
| `vcvtpd2dq vcvttpd2dq vcvtpd2ps` | `x64_cvtpd2dq`, `x64_cvttpd2dq`, `x64_cvtpd2ps` | the same on each half; every one gives 8 bytes, with zeros above |
| `vblendvps vblendvpd` | `x64_blendvps(t, b, mask)` on a copy `t` of the first source; the mask is any register | the same on each half |
| `vinsertps` | `x64_insertps<imm>`, `imm & 0x3f` if the source is in memory | none |
| `vextractps` | `x64_extractps<imm>` | none |

As values, for whoever does not want to go through a `V256`: `x64_dwords_of` and `x64_dwords_toward_zero` take four floats or two doubles; `simde_mm_cvtepi32_pd`, `simde_mm_cvtps_pd` and `simde_mm_cvtpd_ps` are
right as they are.

## Where it differs from the processor

| What | Here |
|---|---|
| Which NaN a sum, difference, product or quotient of two NaNs gives | the processor's answer is the first operand's; a compiler may write the operands of a sum or product in the other order, and ARM prefers a signalling NaN |
| The NaN that `0/0`, `inf - inf`, `sqrt(-1)` and the like make | negative on x86, positive on ARM |
| `rcpps`, `rsqrtps` | the processor's own tables give about 12 bits. A title that depends on their exact bits will see others. Here the results follow the rounding mode of MXCSR, there they do not |
| Exception flags of MXCSR | not recorded, so the signalling and quiet predicates of VEX are the same, and bit 3 of the immediate of `roundps` does nothing |
| Subnormal numbers with DAZ or FTZ set | on x86-64 as on the processor. On ARM64 as `sse_scalar.md` says; `minps` and `maxps` give back a subnormal operand unchanged, where the processor gives 0 |
| Alignment | never checked: the processor stops at 16 bytes of memory that are not at a multiple of 16 |
| Constants | the compiler may compute an operation on two constants itself, and rounds to nearest |

Arithmetic, `cvtps2dq`, `cvtpd2dq`, `cvtpd2ps`, `cvtdq2ps` and `roundps` with bit 2 set follow the mode of the host, which `x64::apply_mxcsr` sets.

## Tests

`nue_test_legacy_x64_instructions_sse_packed_float`: every instruction above against the processor, on ARM64 against what one wrote down. Register, memory (that of 4 and 8 bytes away from its alignment too), the
destination as its own source; all sixteen registers for `addps` and `mulpd`; all predicates, all immediates of `roundps`, `blendps` and their doubles that mean something, a dozen of `dpps`, `dppd`, `shufps` and
`insertps`. All 256 bits of all registers are compared: to the bit, except that any NaN stands for any NaN in sums, products, quotients and roots, and that `rcpps` and `rsqrtps` are compared to 11 bits.

Not tested here, because the cases always run with MXCSR at `1F80`: other rounding modes and flushing. Nor numbers that the random states hardly make: infinities as operands, and doubles from 2147483647 up
to 2147483648, where `cvtpd2dq` and `cvttpd2dq` part. Only the VEX forms use the predicates 8 to 31 of `x64_vcmpps` and `x64_vcmppd`, so the cases of the AVX family are their test. Not run by CI: the branches for a processor that is neither x86-64 with SSE4.1 nor ARM64.

## simde

What it does on ARM64 that this family cannot use, in the copy of this tree (`src/legacy/x360/third_party/simde`), and is therefore written in the header:

| | |
|---|---|
| `min_pd`, `max_pd` | `vminq_f64` and `vmaxq_f64`: a NaN on either side gives a NaN, and -0 is less than +0. `min_ps` and `max_ps` are right as long as nobody defines `SIMDE_FAST_NANS`; nothing here depends on it |
| `cvtps_epi32` | rounds to nearest whatever the mode |
| `cvtpd_epi32` | halves away from zero, whatever the mode; `80000000` for 2147483647.0, which fits |
| `cvttpd_epi32` | `80000000` for 2147483647.0 and for what has a fraction above it, which fit |
| `round_pd` to nearest | halves go away from zero (`vrndaq_f64`), not to even |
| `dp_pd` with `0x13` | the product alone, so -0 where the processor adds +0 and gets +0 |
| `hsub_ps` | adds the negated number: a NaN changes its sign |
| `cmpnlt cmpnle cmpnge cmpngt` | are `cmpge` and so on: false for a NaN instead of true (`sse_scalar.md`) |

The semantics are those of the AMD64 manual, volume 4, and the Intel manual, volume 2. simde (MIT) was read function by function; no code of it was taken, it is called.
