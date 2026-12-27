# a32: the floating point of the ARM11

VFPv2 of the Nintendo 3DS: 32 single registers that are 16 double ones, and FPSCR. The decoder is `a32/decode/vfp.cpp`, the emitter `vfp.cpp` in this folder, and what the text calls is
`include/nue_legacy/arm/a32/vfp.h`. It follows ARM's manual of that very processor (ARM11 MPCore, DDI 0360F, chapters 16 to 20) where that differs from the description of the architecture.

| Group | Instructions | In the text |
|---|---|---|
| Arithmetic | `vadd vsub vmul vnmul vdiv vsqrt`, `vmla vmls vnmla vnmls` with two roundings | `c.s[0] = a32_vmla(c.s[0], c.s[1], c.s[2], c.fpscr);`, doubles over `c.d` |
| Bits | `vmov vabs vneg` between registers | `c.sw[0] = c.sw[1] ^ 0x80000000u;`: nothing is flushed, a NaN keeps its bits |
| Comparison | `vcmp vcmpe`, with 0 too | `a32_vcmp(c.s[0], c.s[1], c.fpscr);` |
| Conversion | between the sizes; from and to integers with and without sign; `vcvt` towards zero, `vcvtr` as FPSCR says | `c.sw[0] = a32_vcvtr_s32(c.s[1], c.fpscr);` |
| Transfer | one register, two, half of a double | `c.r[1] = c.sw[0];` |
| Status | `vmsr`, `vmrs`, `vmrs apsr_nzcv` | `A32_VMSR(c.r[0]);`, `c.r[0] = c.fpscr;`, and each of the four flags that somebody reads |
| Memory | `vldr vstr vldm vstm vpush vpop`, `fldmx fstmx` | `c.sw[0] = A32_LD32(c.r[0]);`; a literal that nobody can write is a number |

Older tools write `fadds`, `fmacd`, `fmstat`, `fldmiax` for the same words. Thumb state of this processor has none of them.

For the pass that puts registers into locals: `c.s`, `c.d`, `c.sw`, `c.dw` and `c.fpscr` are words for the context too. The functions `a32_v*` see their arguments and nothing else; `A32_VMSR` writes `c.fpscr` and the
host's mode, and none of the processor's registers.

## The fast path

The host computes, in the guest's rounding mode and with its flush to zero: `a32_set_fpscr` puts both into the host's control register when the guest writes FPSCR, `a32_run` has it in force
around the guest, and what answers the guest takes `A32HostMode`. Then **one comparison of the result** decides. A result that is not 0, NaN, infinite, or the smallest or largest normal number is the
console's as it stands, whatever FPSCR says. Only the others go to a function outside the usual path (`a32_product_exactly` and its like), which works out from the operands what the console has. So there is no
test of FPSCR in front of an operation, nothing is assumed about what a title writes there, and no option is needed.

A sum lets +0 through as well, because the two never disagree about it; a difference and a product cannot (`vfp.h` says when). A product with a zero in it therefore takes the longer way.

Three things the compiler must not do, and what keeps it from them: join a product and a sum (`-ffp-contract=off`); calculate with constants, which it does to the nearest and without flushing
(`a32_unknown`); move an operation over a change of FPSCR, or take an equal one from before the change for it (operands and results are in the context, and the change is a call that may write it; for constants `a32_unknown` again).

## What the console does that a host does not

Checked against 26,912 answers of an ARM11 (`vadd.f32`, `vsub.f32`), which Dynarmic collected.

- With flush to zero, a number too small to be normal is **+0, whatever its sign**, as an operand and as a result: `-0 - (-1e-45)` is -0. x64 and arm64 keep the sign.
- Whether a result is too small is decided **before** it is rounded, as on arm64; x64 decides afterwards. A product a quarter of a unit below the smallest normal number is 0 on the console.
- With default NaN every NaN that comes out of arithmetic is 0x7FC00000, also out of `vnmul`.
- `vmov`, `vabs` and `vneg` are no arithmetic. Comparisons are: they take small numbers for 0 (the manual of the older ARM1136 says otherwise).
- A number too large for an integer becomes the nearest one there is, and NaN 0.

## Which cumulative flags are kept

| Flag of FPSCR | |
|---|---|
| IOC, invalid operation; DZC, division by zero; OFC, overflow | kept: a result that raises one of them is always among those that take the longer way |
| UFC, IXC, IDC: underflow, inexact, small operand | **not kept**: they stay as the guest wrote them. Each would cost every operation a look at the host's status register |

`vmsr` and `vmrs` carry the bits that the register has (0xF3F79F9F); the others read as 0. The flags of the last comparison are in bits 31 to 28 at all times.

## Short vectors

With LEN in FPSCR, an operation whose destination is outside the first bank (from s8, from d4) runs over LEN + 1 registers, STRIDE apart, and round in the bank of each operand; an `m` in the first bank stays the same register.
Compilers never set LEN, but hand-written matrix code for the console does. Only the running guest knows, so such an operation asks:

```
if (A32_VFP_LEN) a32_vfp_vector<A32Vfp::Mla>(c.s, 24, 12, 1, c.fpscr);
else c.s[24] = a32_vmla(c.s[24], c.s[12], c.s[1], c.fpscr);
```

That is one load and one branch that is never taken, and none for a destination in the first bank. No function is assumed to be entered with LEN 0, although the procedure call standard asks for it: a wrong guess
would be a wrong number without a message. A port that knows its program may compile the code with `-DA32_VFP_LEN=0`.

Conversions, comparisons, loads and transfers never are vectors. Lengths and strides that use a register twice are open in the manual; here each step reads what the ones before it wrote.

## Refused

In the decoder, with a reason that the message of the analysis repeats: a double register above d15; pc in a transfer; two words into one register; a pair that begins with s31; a block of no registers, past the last register, of neither
direction, or that moves pc. Without a reason, because this processor has no such instruction: constants in `vmov`, fused multiplications, fixed point, half precision, NEON, and `vmsr`, `vmrs` with bits set that should be zero.

## Accepted and ignored

- The enable bits of FPSCR (15, 12 to 8) are kept and read back, and trap nothing. The console would call a handler of its kernel.

## Missing

- **`vmov.32 d0[1], r0` and `vmov.32 r0, d0[1]`** (`fmdhr`, `fmrdh`), the upper half of a double register, are `Undefined` through `decode_arm()`. Decoder and emitter have them, but the table of rows
  (`third_party/dynarmic/a32_vfp.inc`) gives `VMOV_from_i32` and `VMOV_to_i32` to the ARMv7, and they came with the first VFP: `V7` has to be `V6` in those two lines, which belong to the package of the decoder.
- `vmrs` of the unit's identification (`fpsid`, `mvfr0`, `mvfr1`): no row either.
- Costs for `safe_points = "blocks"` (`passes/time.cpp`): each instruction counts as one fetch.

## Not verified

- NaN without default NaN: the console leaves it to its kernel, which nobody has described. Here it is ARM's rule: the first operand that signals, or else the first that is a NaN, made quiet.
- The sign of the zero that `vnmla` has when its product was flushed and its accumulator is 0: read from the manual ("identical to the equivalent sequence"), not measured. Likewise every operation but `vadd.f32` and `vsub.f32`: the manual
  and the exact model stand behind them, and no answers of a console.
- Titles that leave FPSCR as a new thread has it (0x03C00000, towards zero) and count on it: all modes work the same way, none was seen in a title.

## Tests

`tests/legacy/arm/test_a32_vfp*.cpp` and the folders `a32/vfp`, `a32/vfp_vectors` beside them. All of them ran in CI (`legacy-arm`) on Linux (x64 and arm64) and on Windows. The two words named under "Missing" are tested in the
decoder and the emitter only, not through the tool. The Android job has not seen `vfp.h`: only recompiled code and the tests include it, and it builds neither.

| Test | What it holds against what |
|---|---|
| `a32/vfp_vectors` | the 26,912 answers of an ARM11: every result and the kept flags of `vfp.h`, and all six flags of the exact model below |
| `test_a32_vfp.cpp` | the nine operations with two and three operands and `vsqrt`, single and double, bit for bit against a model that works in whole numbers (`a32/vfp/model.hpp`): 176 x 176 edges, cubes of 20 and random numbers, in four roundings with and without flush to zero and default NaN; 40 cases by hand from the manual; constants that the compiler must not work out |
| `test_a32_vfp_convert.cpp` | conversions and comparisons the same way, and Table 20-5 of the manual |
| `test_a32_vfp_vector.cpp` | short vectors: the manual's examples, ends of banks, STRIDE 2; every operation at random places |
| `test_a32_vfp_decode.cpp` | 1,006 words with the texts of LLVM's disassembler (23.1; `make_words.py`), 1,500 words beside them that are none; reasons; records |
| `test_a32_vfp_text.cpp` | the statements of each group, and that every word becomes one |
| `a32/vfp`, two cases | the whole tool. `instructions`: 151 instructions as recompiled code in 80 settings of FPSCR, with a second reader of their texts, everything else unchanged. `functions`: a matrix product one number after the other and with LEN 4, a normalised vector, all 14 conditions after `vcmp` and `vmrs`, blocks with `fldmx`, literals |
