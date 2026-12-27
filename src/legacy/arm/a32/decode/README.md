# a32/decode: the 32-bit decoder

From a word of ARM state or a halfword of Thumb to one record (`a32/instr.hpp`), for the three processors: ARMv4T (ARM7TDMI), ARMv5TE (ARM946E-S), ARMv6K with VFPv2 (ARM11).
Analysis, emission and messages work on the record and never look at the word.

| File | What it does |
|---|---|
| `tables.hpp`, `tables.cpp` | the rows of `third_party/dynarmic` and how they are found; five rows at the end of the ARM table are NUE's |
| `arm.cpp` | ARM state: every group of the ARMv4T, the coprocessor instructions, what is left of the ARMv5TE |
| `dsp.cpp` | the ARMv5TE's saturating additions and 16-bit multiplications |
| `thumb.cpp` | Thumb, as the ARM instruction that does the same; the two halves of `bl` and `blx`, together and alone |
| `rules.cpp` | what a row takes and the architecture does not define |
| `media.cpp`, `vfp.cpp` | the ARMv6 and VFP: packages of their own |
| `format.cpp`, `format_v6.cpp` | the text of an instruction, for comments in generated code and for messages |

## The record

- A register that the text does not name is there as well: `rd` 14 of every call, `rn` 13 of `push` and `pop`, `rn` 15 of a literal load.
- `target` is a key (bit 0: Thumb) for a branch and an address for anything relative to pc. `ldr pc, [pc, #-4]` has the address of the word that holds the destination, not the
  destination: whoever translates it reads the word, or loads it.
- `mrc` into r15 writes the four flags: `rd` 15 with `s`, and `writes_pc()` is false.
- What is refused is `Op::Undefined` with nothing else in the record but the place, the word and, when a rule of `rules.cpp` said so, `why`. `format()` writes the reason too.

## What is refused although a row matches

`Undefined` is evidence of data where the analysis guesses, and a problem to look at in proven code.

| Rule | Because |
|---|---|
| `ldm`, `stm` without registers; with pc as the base | the ARM7 moves pc and 64 bytes for an empty list, the ARM9 only the base. Test ROMs do it, compilers do not |
| pc in a multiplication, `clz`, saturation, `swp`, `mrs`, `msr`, `blx`, as an offset, as the amount of a shift | no value is the right one |
| a transfer that moves pc as its base; pc as a byte, as a halfword, or as user mode (`ldrt`) | the same |
| `ldrd`, `strd` of an odd register or of lr and pc | the first is undefined, the second has no use |
| a halfword, signed byte or pair with P 0 and W 1 | `ldrht` and its relatives came with the ARMv6T2 |
| both halves of a 64-bit product in one register; `mrrc` into one register | |
| `bkpt` with a condition; `msr` that names no field (register, or the saved status) | |
| Thumb: `add pc, pc`; `cmp` of pc; `bx pc` from an address that is no multiple of 4 | |
| coprocessors on the ARM7TDMI; coprocessors other than 14 and 15 on the others | they are not there, and the console would raise its undefined exception. 10 and 11 of the ARM11 are VFP |
| condition 15 | nothing on the ARMv4; from the ARMv5 on only `blx` and `pld`, and what the ARMv6 put there. The coprocessor instructions of that space (`mcr2`, `ldc2`...) have no coprocessor here |
| fields that must be zero or one | later processors use that space, and data seldom has them right |

## Where NUE takes more than the manual promises

All of this is UNPREDICTABLE in ARM's manual. The processors agree about it, and code relies on it.

| Taken | Who has it |
|---|---|
| a load or store whose base is also the register moved, with writeback (`ldr r0, [r0], #4`) | hand-written code; gba-tests |
| the base in the list of `ldm` and `stm` with writeback | hand-written code; gba-tests. What is loaded or stored differs by processor: `emit/block.cpp` |
| the offset register as the base with writeback (`ldr r0, [r1, r1]!`) | allowed from the ARMv6 on |
| `ldm ...^` and `stm ...^` that move their base | context switches |
| rd the same as rm in `mul`, `mla` and the long ones | Thumb's `mul` can be nothing else |
| `swp` with the base as one of the others | locks written by hand |
| pc as the shifted register or the first operand with a shift by register: it reads 12 further | gba-tests |
| `mov`, `add` and `cmp` of two low registers in Thumb's form for the high ones | the ARMv6 allowed what the processors did before |
| `msr cpsr` with a constant and no field: `Nop` | that it does nothing is why the ARMv6K has its hints there |
| `bxj` as `bx` | nobody switches Jazelle on |

`mov` and `mvn` with something in the unused field for rn are refused: disassemblers read some of them, and no compiler writes them.

## Missing

- `media.cpp` and `vfp.cpp` belong to other packages; until they are written those instructions are `Undefined` on the ARM11.
- The profile `v8a32` (32-bit titles of the Switch) reads as `v6k`: no Thumb-2, no NEON, no `movw`.
- The text of an immediate does not say when its rotation is not the one an assembler would choose. The record has it where it matters (`rotated`).

## Tests

`tests/legacy/arm/test_a32_decode*.cpp`. The texts come from a second decoder, `tests/legacy/arm/a32/decode/reference.py`, written from the encoding tables of the architecture as a
tree over the bits; it shares nothing with this folder. All five programs run in CI (`legacy-arm`) on Linux and Windows. Not run anywhere: the words of the ARM11 in `test_a32_decode_format.cpp` while
`media.cpp` and `vfp.cpp` refuse them; the test says how many it left out.

| Test | What it holds against what |
|---|---|
| `test_a32_decode_thumb.cpp` | all 65,536 halfwords and every first half of a `bl` with seven kinds of second half, for ARMv4T and ARMv5TE, as checksums of 64 texts each |
| `test_a32_decode_words.cpp` | 2,016 ARM words with their texts, some for every row of the table; 131,072 words that meet all combinations of bits 27 to 20 and 7 to 4, as checksums; each processor keeps the meaning of what the one before it had |
| `test_a32_decode.cpp` | the fields of single words: implicit registers, literals, coprocessors, each refusal beside its nearest instruction, each allowance |
| `test_a32_decode_format.cpp` | the texts of the ARMv6 and VFP, from records and from words |
| `test_a32_decode_asm.cpp` | the assembler of the guests (`a32_asm.hpp`), read back; five guests whose words clang gave |

`compare.py` in the same folder holds the reference against `llvm-objdump` and Capstone. With LLVM 23.1 and Capstone 5.0.7, over 133,079 ARM words and 77,824 Thumb cases, there is
no instruction that the reference reads and they read differently, except for the `nop` above, which has the names of the ARMv6K's hints there (they also write `adr r1, #8` for
`add r1, pc, #8`). What only they read is later architectures, and the refusals of the table above. In Thumb they join a lone half of `bl` with whatever follows, as Thumb-2 does.
