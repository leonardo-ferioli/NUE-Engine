# Packed integers, SSE2 to SSE4.2

Written by `recomp/emit_sse_packed_integer.cpp` over the helpers of `include/nue_legacy/x64/x64_sse_packed_integer.h`. Legacy (not VEX) encodings, `xmm` registers: 118 mnemonics.

| Instructions | Forms | |
|---|---|---|
| `pand pandn por pxor` | register, 16 bytes of memory | |
| `paddb paddw paddd paddq`, `psubb psubw psubd psubq` | the same | |
| `paddsb paddsw paddusb paddusw`, `psubsb psubsw psubusb psubusw` | the same | stop at the limits |
| `phaddw phaddd phaddsw phsubw phsubd phsubsw` | the same | |
| `pavgb pavgw`, `pabsb pabsw pabsd`, `psignb psignw psignd`, `psadbw` | the same | |
| `mpsadbw` | the same; all immediates | bits 3 to 7 do nothing |
| `pmullw pmulld pmulhw pmulhuw pmulhrsw pmuludq pmuldq pmaddwd pmaddubsw` | the same | |
| `pcmpeqb pcmpeqw pcmpeqd pcmpeqq`, `pcmpgtb pcmpgtw pcmpgtd pcmpgtq` | the same | |
| `pminsb pminsw pminsd pminub pminuw pminud`, the same with `pmax`, `phminposuw` | the same | |
| `psllw pslld psllq`, `psrlw psrld psrlq`, `psraw psrad` | count in a register or in 16 bytes of memory, of which 8 count; count by immediate | beyond the width: 0, or copies of the sign |
| `pslldq psrldq` | by immediate | beyond 15: 0 |
| `pshufb`, `punpcklbw punpcklwd punpckldq punpcklqdq`, `punpckhbw punpckhwd punpckhdq punpckhqdq` | register, 16 bytes of memory | |
| `packsswb packssdw packuswb packusdw` | the same | |
| `pshufd pshuflw pshufhw palignr pblendw` | the same; all immediates | |
| `pblendvb` | the same | the mask is `xmm0`, which may be the destination too |
| `pmovsxbw pmovsxbd pmovsxbq pmovsxwd pmovsxwq pmovsxdq`, the same with `pmovzx` | register, 8, 4 or 2 bytes of memory | |
| `pextrb pextrw pextrd pextrq` | to a general register, whose other bits become 0; to memory; both encodings of `pextrw` | bits of the immediate past the last element do nothing |
| `pinsrb pinsrw pinsrd pinsrq` | from a general register or memory | the same |
| `pmovmskb` | to a general register | |
| `ptest` | register, 16 bytes of memory | ZF and CF, the other four 0; only those that somebody reads |
| `maskmovdqu` | to the memory at `rdi` | only the chosen bytes are written |

## What the instruction set has and this family does not

By Zydis's `isa_set`, without the instructions on floats and doubles (`sse_scalar.md`, `sse_packed_float.md`). Nothing of it is missing from the SSE families: each has another owner, whose own notes say how far it is.

| Set | Instructions | Whose |
|---|---|---|
| `SSE`, `PENTIUMMMX`, `SSE2MMX`, `SSSE3MMX` | the forms with `mm` registers of the mnemonics above, `pshufw maskmovq movntq emms`; here they answer false | the MMX family (`emit_mmx.cpp`) |
| `SSE2` | `movdqa movdqu movd movq movntdq` | scalar and moves (`sse_scalar.md`) |
| | `movdq2q movq2dq` | the MMX family |
| | `movnti` | integers (`emit_integer.cpp`) |
| `SSE`, `SSE2` | `sfence lfence mfence` | the system family |
| `SSE3`, `SSE4` | `lddqu`, `movntdqa` | scalar and moves |
| `SSE3` | `fisttp` | the x87 family |
| `SSE42` | `crc32` | bits (`bits.md`) |
| | `pcmpestri pcmpestrm pcmpistri pcmpistrm` | the system family, with their VEX forms |

## For the VEX forms

With a `LaneOp` (`lane_ops.h`): all but the last five rows of the first table (`pblendvb` is the sixth without one). `lane_op_of_vex` has them.

- Only the forms of 128 bits exist on the console. Those of 256 bits are AVX2, whatever the `LaneOp` says: for `vpmovsx` and `vpmovzx` it would be wrong too, since they are not the same thing done twice.
- The eight shifts of elements have two entries: `lane_op_of_vex(m, true)` is the one by immediate, whose helper has no source. `vpslldq` and `vpsrldq` have that one only. For every other mnemonic with an
  immediate (`vpshufd`, `vpalignr`, ...) it is null, and `lane_op_of_vex(m)` is right. So with an immediate as the last operand: ask for the first, and if it is null, for the second.
- `vmpsadbw` says `upper_shift` 3, for whoever wants AVX2 one day.

By hand, with these helpers:

| | |
|---|---|
| `vpblendvb` | `x64_pblendvb(t, b, mask)` on a copy `t` of the first source; the mask is any register |
| `vpinsrb vpinsrw vpinsrd vpinsrq` | `x64_pinsrb<place>(t, value)` and its kin on a copy of the first source; the value is a `uint32_t` (`uint64_t` for `q`) of which the low bits count |
| `vpextrb vpextrw vpextrd vpextrq`, `vpmovmskb` | `x64_pextrb<place>(s)` and its kin, `x64_pmovmskb(s)`: the element or the mask, with zeros above |
| `vptest` | 128 bits: `x64_ptest`. 256 bits, which AVX has: `x64_none_of(a, b)` and `x64_all_of(a, b)` of both halves, joined by and, are ZF and CF for `x64_test_flags`, which also makes the other four 0 |
| `vmaskmovdqu` | `x64_maskmovdqu(address, v, mask)` |

`vtestps` and `vtestpd` set the same flags from the signs alone: `x64_test_flags`.

## Where it differs from the processor

| What | Here |
|---|---|
| Alignment | never checked: the processor stops at 16 bytes of memory that are not at a multiple of 16 |
| `maskmovdqu` | an ordinary write, without the weaker order and without emptying the cache. With no byte chosen it does not touch the memory, where a processor may still fault for the page |
| Order between threads | vector accesses are plain, as `x64_memory.h` says. `pextrb` and its kin to memory, and `pinsrb` and its kin from it, are ordered like those of a general register |

## Tests

`nue_test_legacy_x64_instructions_sse_packed_integer`: every instruction above against the processor, on ARM64 against what one wrote down. Register, memory (that of less than 16 bytes away from its
alignment too), the destination as its own source; all sixteen registers for the shifts, `pcmpeqq`, `ptest` and `maskmovdqu`; the immediates around the edges of each shift, ten for each shuffle, all that mean
something for `mpsadbw`, and some with bits that mean nothing. All 256 bits of all registers, the six flags and the memory are compared to the bit.

Not tested: `pmaddwd` with four factors of -32768, the one sum that wraps, which the random states hardly make; `maskmovdqu` with a prefix for `fs`, `gs` or an address of 32 bits, which the cases cannot have. Not
run by CI: simde's own versions, for a processor that is neither x86-64 with SSE4.2 nor ARM64.

## simde

What it does on ARM64 that this family cannot use, in the copy of this tree (`src/legacy/x360/third_party/simde`):

| | |
|---|---|
| `srl_epi16 srl_epi32 srl_epi64 sra_epi16` | compare the count as a number with a sign: one with bit 63 set counts as small, and its low half becomes a shift to the left. `x64_shift_operand` makes every count above 64 a 64 first, off x86-64 only |

The others were read function by function in their ARM64 branch and agree with the manuals (Intel, volume 2; AMD64, volume 4). `minpos_epu16`, `mpsadbw_epu8` and `maskmoveu_si128` are loops over the
elements there; the last is not used on any host, because the processor's own goes around the cache. No code was taken from simde (MIT), it is called.
