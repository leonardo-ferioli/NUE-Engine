# String instructions and atomic operations

Written by `recomp/emit_string.cpp` and `recomp/emit_atomic.cpp` over the helpers of `include/nue_legacy/x64/x64_string.h` and `x64_atomic.h`.

| Instructions | Forms | Flags |
|---|---|---|
| `movs stos lods` | 8 to 64 bits; alone, `rep`, and `repne`, which processors take for `rep`; both directions (`df`) | none |
| `cmps scas` | 8 to 64 bits; alone, `repe`, `repne` | all six, of the last pair that was compared; none with a count of 0 |
| `lock` + `add adc sub sbb and or xor inc dec neg not` | 8 to 64 bits, register or immediate | as without the prefix, from the value that was really in memory |
| `lock` + `bts btr btc` | 16 to 64 bits; an offset in a register has a sign and reaches the whole string of bits around the address, an immediate counts modulo the width | CF |
| `xchg` with memory | 8 to 64 bits, with or without the prefix: always locked | none |
| `xadd cmpxchg` | 8 to 64 bits, register or memory; locked with the prefix, plain without it | as `add` and as `cmp` of the accumulator with the destination |
| `cmpxchg8b cmpxchg16b` | with and without the prefix | ZF |

- With the prefix 67 the string instructions use `esi`, `edi` and `ecx` and clear the upper halves of those they write. A segment (`fs`, `gs`) is the source's only.
- `movsd` and `cmpsd` are also names of SSE2: those answer false here and go to the scalar family.
- `cmpxchg` with 32 bits: equal, the destination register is zero-extended and `rax` keeps all of its 64 bits; not equal, `eax` is zero-extended and the destination keeps its 64 bits.
- The liveness of flags: a repeated `cmps` or `scas` writes its flags only if the count is not 0, so it does not end the life of the flags before it.

## Copies

`rep movs` is byte-exact, element after element in its direction. What it does depends on the distance between the two ranges:

| Ranges | |
|---|---|
| apart | one `memcpy` |
| the destination ahead of the source (in the direction of the copy), by an element or more | a pattern repeats: `memcpy` of what is ready, which doubles each time |
| ahead by less than an element | element by element |
| behind | pieces of 32 bytes, each read before it is written |

`rep stos` is a `memset` where all bytes of the element are the same, else a loop. If a 32-bit address wraps around on the way, both go element by element.

## Several threads

On x86-64 hosts a locked instruction becomes the same instruction. On the others:

- **Fences.** A locked instruction is a full fence, also a `cmpxchg` that does not store. After it comes `dmb ish`, unless the port is compiled for processors with the atomic instructions of
  ARMv8.1 (`__ARM_FEATURE_ATOMICS`) and it stored: those are full fences themselves. A repeated copy or fill is made of plain accesses between two fences: the one before keeps it behind
  the stores that precede it, the one after keeps what follows behind it. A function named in the configuration's `plain_memory` has none around its `rep movs` and `rep stos`.
- **Addresses that are not a multiple of the operand's size** are allowed on x86 and stop an ARM64 processor. Where the operand is inside an aligned word of 8 or 16 bytes, that word is
  exchanged: atomic for everybody. Where it crosses a boundary of 16 bytes, a plain access is made under one or two of 32 global locks (one per 64 bytes of memory). That is atomic
  against other locked instructions at the same kind of address, and **not** against aligned locked instructions, plain stores or host code that touch the same bytes. The locks are a variable of
  the header: code in two shared libraries that do not share symbols has two sets.
- `cmpxchg16b` is the instruction itself on x86-64, in inline assembly: the compiler's builtin is a call into libatomic wherever `-mcx16` is missing. On ARM64 it is the builtin, which clang
  writes in line; gcc calls libatomic there.

## Where it differs from the processor

| What | Here |
|---|---|
| A fault in the middle of a repeated instruction | `rcx`, `rsi` and `rdi` still have their values from before it, not those of the element that failed. Running it again is right unless the copy overwrites a source that it has still to read then (a destination that overlaps from behind) |
| `rep lods` | reads the last element only |
| A count of 0 with the prefix 67 | nothing changes, as on AMD's processors. Intel's clear the upper halves of some of the registers |
| Elements of a repeated copy or fill, seen from another thread | no order among them; the console's processor promises none either. Bytes of one element may arrive apart if it is not aligned |
| `cmpxchg` without the prefix, not equal | does not write; the processor writes the old value back |
| `cmpxchg16b` at an address that is not a multiple of 16 | `x64_trap` with the instruction's address; a general protection fault on the processor |
| `lock bts [m], r` with the prefix 67 | the address wraps at 4 GiB before the bit offset is added, not after |
| `xacquire`, `xrelease` | ignored: the console's processor does not know them |
| AF of `lock and`, `or`, `xor`; OF SF AF PF of `lock bts`, `btr`, `btc` (undefined) | left as they were |

## Tests

| Test | |
|---|---|
| `nue_test_legacy_x64_instructions_string` | every string instruction, width and prefix against the processor: up to 31 elements, both directions, destinations 0 to 7 bytes above the source |
| `nue_test_legacy_x64_instructions_atomic` | every form of the table against the processor on one thread, at aligned addresses, inside 8 bytes and across 8 |
| `nue_test_legacy_x64_atomic` | the helpers alone, on every host: eight threads that count at each width, by exchange of 16 bytes, and at addresses inside 8 bytes, across 8, 16 and 64, with others counting in the bytes on both sides; a ticket lock; that a locked instruction and a repeated one keep the order other threads see; `cmpxchg` and its kin when the comparison holds; bit offsets far outside the operand; copies over every distance from -70 to 70 bytes and of 1 MB at 1, 3, 16 and 17; 32-bit addresses |

The 32-bit addresses and the segment of the string instructions cannot run in the second and first: the memory of the cases is above 4 GiB, and `fs` is the host's. `cases_string.cpp` compares
the line that the tool writes for them. The address computation of a locked instruction is the common one of `emit_operands.cpp`.

Not run by CI: the shorter fences of a port compiled for ARMv8.1 and later (`__ARM_FEATURE_ATOMICS`); CI's ARM64 builds are for any ARMv8 processor. The two tests of order can only catch a
missing fence on a machine that reorders, and only some of the time.

On x86-64 the order of ordinary loads and stores around these instructions is kept by the processor. That the compiler keeps it among plain accesses is not the business of these helpers: a
locked instruction and a repeated one are a barrier for it, `X64_LOAD` and `X64_STORE` are not (`x64_memory.h`).

The semantics are those of the AMD64 manual, volume 3. Read to settle doubts, no code taken: blink `blink/string.c` (ISC), box64 `src/emu/x64run.c` and `x64run0f.c` (MIT: the count of 0 with prefix
67), FEX (MIT): its tests of `cmpxchg` and of overlapping copies, and `ArchHelpers/Arm64.cpp`, which also exchanges the aligned word around an unaligned operand.
