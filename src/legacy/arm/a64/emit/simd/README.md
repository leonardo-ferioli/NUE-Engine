# Advanced SIMD of 64-bit code, and the cryptographic extension

`../simd.cpp` asks one file of this folder after the other for the text of an instruction. The text is one call of `nue_legacy/arm/a64/simd.h`, or some for loads and stores of several registers. What
an instruction does stands in that header and nowhere else, so one group at a time can be replaced there, by a host's own instructions for one.

| File | Instructions | Names in `include/nue_legacy/arm/a64/simd/` |
|---|---|---|
| `integer.cpp` | `add sub mul mla mls neg abs`, `smax smin umax umin`, `sabd uabd saba uaba`, `shadd uhadd srhadd urhadd shsub uhsub`, `pmul`; the pairwise ones, `saddlp uaddlp sadalp uadalp`; `cls clz cnt rbit`, `urecpe ursqrte` | `integer.h`, `number.h` for the last two |
| `compare.cpp` | `cmeq cmge cmgt cmhi cmhs cmtst`, with 0 too; `and bic orr orn eor not bsl bit bif`, `mov` of a register | `integer.h`, `lanes.h` |
| `immediate.cpp` | `movi mvni fmov orr bic` with a number: the text has the finished one | `lanes.h` |
| `move.cpp` | `dup ins umov smov`, `ext`, `zip1 zip2 uzp1 uzp2 trn1 trn2`, `rev16 rev32 rev64` | `lanes.h` |
| `table.cpp` | `tbl tbx` with 1 to 4 registers | `lanes.h` |
| `shift.cpp` | `shl sshr ushr srshr urshr ssra usra srsra ursra sri sli`, `sshl ushl srshl urshl` | `integer.h` |
| `wide.cpp` | the long, wide and narrow ones with their `2` forms: `saddl` to `umlsl`, `sshll ushll shll`, `xtn shrn rshrn addhn raddhn subhn rsubhn`, `pmull` of 8 and of 64 bits | `integer.h` |
| `saturate.cpp` | all that set QC: `sqadd uqadd sqsub uqsub suqadd usqadd sqabs sqneg`, the shifts to the left by a number and by a register, the narrow ones with a shift and without, `sqdmulh sqrdmulh sqdmull sqdmlal sqdmlsl` | `saturate.h` |
| `element.cpp` | products with one lane of a register, whole numbers and floating point | those of the above |
| `across.cpp` | `addv saddlv uaddlv smaxv sminv umaxv uminv`, `fmaxv fminv fmaxnmv fminnmv` | `integer.h`, `number.h` |
| `number.cpp` | floating point in lanes, and its scalar forms that `../float.cpp` does not have: `fadd` to `fdiv`, `fmla fmls`, `fmulx fabd`, `fmax` and its kin, the pairwise ones, `fsqrt`, `frecpe frecps frecpx frsqrte frsqrts`, `fcmeq fcmge fcmgt facge facgt` and those with 0 | `number.h` |
| `convert.cpp` | `frintn` to `frinti`; `fcvtns` to `fcvtzu`, `scvtf ucvtf`, with bits behind the point too; `fcvtl fcvtn fcvtxn` | `convert.h`, `float.h` |
| `structure.cpp` | `ld1 st1` of 1 to 4 registers, `ld2 ld3 ld4 st2 st3 st4`, single lanes, `ld1r` to `ld4r`; without moving the base, by the length, by a register | `structure.h`, the macros of `code.h` |
| `crypto.cpp` | `aese aesd aesmc aesimc`, `sha1c sha1p sha1m sha1h sha1su0 sha1su1`, `sha256h sha256h2 sha256su0 sha256su1` | `crypto.h` |
| `absent.cpp` | what the table has for later processors: refused | |

That is every form of ARMv8.0 and its cryptographic extension: 9,725 encodings when registers are left aside (the test counts them), 374 rows of the table and 16 instructions that it does not have.
`crc32` and `crc32c` work on general registers and are in `../integer.cpp`, with `nue_legacy/arm/a64/crc.h`.

```
c.v[0] = a64_add<uint8_t, 8>(c.v[1], c.v[2]);                                     add v0.8b, v1.8b, v2.8b: the type of a lane and how many there are
c.v[0] = a64_qadd<int8_t, 1>(c, c.v[1], c.v[2]);                                  sqadd b0, b1, b2: a scalar is one lane; `c` where FPCR is read or FPSR written
c.v[0] = a64_addl<int8_t>(a64_high(c.v[1]), a64_high(c.v[2]));                    saddl2 v0.8h, v1.16b, v2.16b
c.v[0] = a64_join(c.v[0], a64_xtn<uint8_t>(c.v[1]));                              xtn2 v0.16b, v1.8h: the lower half stays
c.v[0] = a64_mul<uint16_t, 4>(c.v[1], a64_dup_lane<uint16_t>(c.v[2], 3));         mul v0.4h, v1.4h, v2.h[3]
const uint64_t a = c.x[1];                                                        ld2 {v0.16b, v1.16b}, [x1], #32
const auto p = A64_LOAD128(a);
const auto q = A64_LOAD128(a + 16);
c.v[0] = a64_unzip<uint8_t, 16, 2, 0>(p, q);
c.v[1] = a64_unzip<uint8_t, 16, 2, 1>(p, q);
c.x[1] = a + 32;
```

## How it behaves

- **The upper half.** Every form of 64 bits or fewer clears the rest of its register, reductions and scalar comparisons too. `2` forms that narrow write the upper half and keep the lower one, and those
  that widen read the upper halves of their operands.
- **QC**, bit 27 of FPSR, is set by every saturating instruction when a lane that belongs to its form stopped, and stays until the guest writes FPSR. This is always so, whatever `A64_FLOAT_STATUS` says.
- **Floating point** has the console's results bit for bit in each mode of FPCR, by the way that `../FLOAT.md` describes: the host calculates all lanes, one comparison looks at all of them, and only a
  lane that does not pass is worked out again. The estimates are those of the table in ARM's manual, which leaves no freedom in them.
- **Registers.** Lists go on from v31 to v0. Loads and stores of several registers write the base last, so that an address that faults leaves it as it was.

## Accepted, and not looked at

- Alignment: the console lets these instructions read and write anywhere, and so does this.
- The order in which one `ld3` or `st4` touches its lanes, which ARM leaves open: here 16 bytes at a time (8 at the end where fewer are left). Nothing beyond the bytes of the instruction is touched.
- The bits of FPCR that the processor does not have either (traps, FZ16).

## Where it differs from the console

- The flags of FPSR for floating point (invalid, division by zero, overflow, underflow, inexact, flushed operand) are kept only with `A64_FLOAT_STATUS=1`; see `../FLOAT.md`.
- Time. `aese`, `sha256h` and `pmull` of 64 bits are steps of a few cycles there, and here loops over bytes and words, the same on every host. A title that ciphers much of what it streams wants the host's
  instructions behind `crypto.h`; none has been measured.

## Refused, by name

The tool fails and says where; with `allow_problems` the guest stops there.

- "arithmetic with halves came with ARMv8.2, and this processor has none", 29 rows: `fabs fneg fmov`, `frinta` to `frintz`, `frecpe frecpx frecps frsqrte frsqrts`, `fcmeq` with a register and with 0, `fmla fmls` with a
  register and with a lane, all of them with halves; also `scvtf` and `fcvtzs` with bits behind the point when their size says halves.
- "it came with a later processor", 24 rows: `sdot udot fcmla fcadd`, SM3, SM4, SHA-512, SHA-3 (`eor3 bcax rax1 xar`).
- Combinations of fields that mean nothing: `.1d` where there is no such arrangement, lanes of a size that an instruction does not have, an `ext` that begins behind its first operand, and the like.

`fjcvtzs`, `sqrdmlah`, `fmlal` and the others that no row of the table has are "nothing that this processor has" for the decoder, before anybody asks here.

## Missing, and not in this folder

The table of instructions (`third_party/dynarmic/a64.inc`) has no row for 16 instructions of the processor, so the decoder refuses programs that have them before this folder is asked. The emitter knows them already, by
their words, and `simd.h` does what they do; both are tested, but for the way through a whole program and `native`. The rows, in that file's notation:

```
SQDMLAL_vec_1  01011110zz1mmmmm100100nnnnnddddd      SQDMLAL_vec_2  0Q001110zz1mmmmm100100nnnnnddddd
SQDMLSL_vec_1  01011110zz1mmmmm101100nnnnnddddd      SQDMLSL_vec_2  0Q001110zz1mmmmm101100nnnnnddddd
SQDMLAL_elt_1  01011111zzLMmmmm0011H0nnnnnddddd      SQDMLAL_elt_2  0Q001111zzLMmmmm0011H0nnnnnddddd
SQDMLSL_elt_1  01011111zzLMmmmm0111H0nnnnnddddd      SQDMLSL_elt_2  0Q001111zzLMmmmm0111H0nnnnnddddd
SQRSHL_1       01011110zz1mmmmm010111nnnnnddddd      SQRSHL_2       0Q001110zz1mmmmm010111nnnnnddddd
UQRSHL_1       01111110zz1mmmmm010111nnnnnddddd      UQRSHL_2       0Q101110zz1mmmmm010111nnnnnddddd
SQRSHRN_1      010111110IIIIiii100111nnnnnddddd      UQRSHRN_1      011111110IIIIiii100111nnnnnddddd
SQRSHRUN_1     011111110IIIIiii100011nnnnnddddd      SQDMULL_vec_1  01011110zz1mmmmm110100nnnnnddddd
```

With them there, 144 more functions appear in the guest `vector` without a change to it.

## Tests

All of them passed in CI (`legacy-arm`) on Linux and Windows with x64 processors and on Linux with an ARM one, `native` on the latter; the Android compiler builds the library. No game has been through
this.

| Test | What it checks |
|---|---|
| `test_a64_simd.cpp` | answers by hand from the manual's pseudocode for each group, and the errors that other translators made: lower halves that `2` forms lose, `cls`, NaN of `fmaxnm`, infinities in `frecps`, `sqdmlsl` that stops twice, a shift by a register beyond the lane, halves that are small, and others. AES, SHA-1 and SHA-256 step by step. Each is asked of the model by its word and of `simd.h` by the emitter's text |
| `test_a64_simd_dynarmic.cpp` | the answers of Dynarmic's `tests/A64/a64.cpp`, in the same two ways |
| `test_a64_simd_text.cpp` | the text of each kind of instruction with the high registers, the refusals and their reasons |
| `test_a64_simd_forms.cpp` | 33,624 words, all combinations of fields of Advanced SIMD: the emitter translates those that are instructions and refuses the others, and the model and the tables of LLVM count the same ones. The 16 instructions without a row, against the model. At the end it says which rows no test reaches: the 53 refused ones |
| `a64/vector` `integers`, `numbers` | 3,610 functions of one instruction each, through the recompiler: every form, with some of its shifts and lanes, against the model; 600 sets of registers for whole numbers, 1,500 in 16 modes of FPCR for floating point, all 65,536 halves in 32. Registers, base, memory around it and QC |
| `a64/vector` `functions` | a dot product, a product of 4x4 matrices, colours swapped by `ld4 st4`, colours to grey, `tbl` with 1 to 4 registers, a search for a byte as `memchr` does it, a list of registers over the stack, AES-128 there and back (FIPS 197), SHA-1 and SHA-256 of "abc" (FIPS 180) |
| `a64/vector` `native` | the same words run by the machine itself, on Linux with an ARM processor: what the model says is what a processor does, flags included |
| `a64_vector_status_*` | `numbers` and `functions` compiled with `A64_FLOAT_STATUS=1`: the flags are the model's |

The model (`tests/legacy/arm/a64/vector/model.hpp`) goes one lane after the other, from the manual's classes of encodings, and shares nothing with the emitter or with `simd.h` but the floating point of `float_exact.h` and `simd/exact.h`,
which `native` holds against the processor. The ARM machine of the CI has a later core than the A57, which itself nobody asked: the manual leaves nothing open in these instructions, the estimates included.
