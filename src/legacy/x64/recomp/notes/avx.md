# VEX forms, 256-bit operations, half floats

Written by `recomp/emit_avx.cpp` and `recomp/emit_avx_moves.cpp` over the helpers of `include/nue_legacy/x64/x64_avx.h` and of the SSE families. Zydis counts 255 VEX mnemonics in its sets
`AVX` and `F16C`; 248 are here.

| Instructions | Forms | |
|---|---|---|
| 192 lane instructions (`lane_ops.h`): `vaddps`, `vshufpd`, `vsqrtss`, `vpaddb`, `vpslld` ... | 128 bits; 256 bits for floats and for moves of whole registers; register, memory at any address | `emit_lane_op_vex`, from the description of the SSE family |
| `vmovaps vmovups vmovapd vmovupd vmovdqa vmovdqu`, `vmovntps vmovntpd vmovntdq` | stores of 16 and 32 bytes (their loads and copies are lane instructions) | |
| `vmovss vmovsd vmovd vmovq` | load, store, between registers, from and to general registers | |
| `vmovhps vmovhpd vmovlps vmovlpd` | stores (their loads are lane instructions) | |
| `vmovmskps vmovmskpd`, `vpmovmskb`, `vmaskmovdqu` | 128 bits; the first two 256 bits too | |
| `vucomiss vcomiss vucomisd vcomisd`, `vptest vtestps vtestpd` | register, memory; the last three 128 and 256 bits | all six flags; only those that somebody reads |
| `vpextrb vpextrw vpextrd vpextrq vextractps`, `vpinsrb vpinsrw vpinsrd vpinsrq vinsertps` | register, memory | |
| `vcvtsi2ss vcvtsi2sd`, `vcvtss2si vcvttss2si vcvtsd2si vcvttsd2si` | 32 and 64 bits | |
| `vcvtdq2pd vcvtps2pd vcvtpd2dq vcvttpd2dq vcvtpd2ps` | 128 and 256 bits | |
| `vbroadcastss vbroadcastsd vbroadcastf128`, `vinsertf128 vextractf128 vperm2f128` | all that AVX has | a broadcast from a register is AVX2 |
| `vpermilps vpermilpd` | by an immediate and by a register, 128 and 256 bits | |
| `vblendvps vblendvpd vpblendvb` | 128 and 256 bits, the last 128 | the mask is any register |
| `vmaskmovps vmaskmovpd` | load, store, 128 and 256 bits | what the mask leaves out is neither read nor written |
| `vzeroupper vzeroall` | | |
| `vcvtph2ps vcvtps2ph` | 128 and 256 bits; register, memory; the four roundings and the one of MXCSR | |

## Missing

Nothing that is this family's. The other seven mnemonics of the set `AVX` belong to the system family, with their legacy forms: `vldmxcsr vstmxcsr vpclmulqdq vpcmpestri vpcmpestrm vpcmpistri
vpcmpistrm`; so do `vaes*`, a set of its own. AVX2 (integers of 256 bits among it), FMA and BMI2 are not on the console: the tool reports them as problems.

The count is not made by hand: while the cases are built, `cases_avx.cpp` sends each encoding of the three VEX maps through the tool (eight values of `reg`, memory and register, both lengths,
with and without a second source) and fails the build if one of `AVX` or `F16C` is not translated, or one of AVX2 or FMA is.

## How a VEX form is made

`t = a; helper(t, b); d = t`, where the upper half of `t` is zero from the start. That gives both rules by which a VEX form differs from the legacy one: the bits above the result become 0, and
what a scalar one does not compute comes from the first source. For 256 bits there are two such temporaries, `x64_half<0>(a)` and `x64_half<1>(a)`, and the helper of the SSE family, which knows
only the lower 128 bits, runs on both. The alternative was a second version of each helper that works 16 bytes further on. What clang 18 makes of the temporaries leaves nothing to gain: on x86-64
(`-O2 -msse4.2`) and on ARM64 an addition of 256 bits is two loads, two additions with their memory operands and two stores, three in a row share their registers without going through memory, and
the zeros of a 128-bit form are stored once at the end of the row (looked at with a small program of the same shape, not with a title).

Whether a form is one of 256 bits is asked of its registers, not of `avx.vector_length`: in a scalar form the bit L means nothing, and Zydis reports 256 if it is set.

## Where it differs from the processor

What the notes of the SSE families say of a helper holds for its VEX form: which of two NaNs comes out, the sign of a new one on ARM64, the estimates, the exception flags, subnormal numbers with DAZ
or FTZ set, the order between threads. Besides:

| What | Here |
|---|---|
| Alignment | never checked: the processor stops at `vmovaps`, `vmovntps` and the like at an address that is not a multiple of 16 or 32. All other VEX forms take any address there too |
| Predicates 8 to 31 of `vcmpps` and its kin | the 32 relations; that half of them raise an exception for a quiet NaN is not kept |
| A load or store of 32 bytes | two of 16 on every host, so another thread may see one half before the other. The Jaguar does the same |
| `vmaskmovps`, `vmaskmovpd` | element by element, without the processor's freedom to fault for a page that no chosen element is in |
| `vcvtps2ph` with the rounding of MXCSR | from `X64Context::mxcsr`, which `ldmxcsr` writes, not from the host's mode |
| `vcvtps2ph` of a subnormal float | 0 if DAZ is set, as the manual says. On ARM64 also if only FTZ is, since one bit stands for both |

`vcvtph2ps` and `vcvtps2ph` make and take subnormal halves whatever FTZ and DAZ say, as the manuals ask; they are written with integers, and the few steps with floats are exact.

## Tests

`nue_test_legacy_x64_instructions_avx` (3249 cases): the VEX form of all lane instructions but the plain moves, in 128 and 256 bits where they have both, and what only AVX has.
`nue_test_legacy_x64_instructions_avx_moves` (1357 cases): the rest. Each against the processor, on ARM64 against what one wrote down. The destination is neither source, the first, the second and both; memory at a multiple of 16 or 32 and away from it; all 32
predicates of the compares, all immediates of the roundings, `vshufpd`, `vblendpd` and `vpermilpd` that mean something, and some whose upper bits mean nothing. All 256 bits of all sixteen registers are
compared, to the bit, except that any NaN stands for any NaN in sums, products, quotients and roots, and that the estimates are compared to 11 bits.

The arithmetic of the half floats was tried in a model outside of this repository: all 65536 halves; every float from 2^-26 to 66048 rounded to nearest, toward zero and away from it; and every 1021st of
all bit patterns with the four roundings, against exact arithmetic. None was wrong.

Not tested here:

- that `vmaskmovps` does not even read what the mask leaves out: with a random mask no case can put it on a page that is not there;
- other modes than `1F80` in MXCSR, in which all cases run: `vcvtps2ph` with bit 2 of the immediate rounds to nearest in all of them, and DAZ and FTZ are never set;
- an exception for an address that is not aligned, at which the judge would stop;
- `vcvtps2ph` of a number exactly in the middle between two halves, which the random states hardly make: only the model had all of those.

Not run by CI: the branches for a processor that is neither x86-64 with SSE4.2 nor ARM64.

The semantics are those of the Intel manual, volume 2, and the AMD64 manual, volumes 1 and 4. simde (MIT) is called, no code of it was taken; the copy in this tree has no `f16c.h`, so the half floats are
written here.
