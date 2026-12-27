# a32/emit, a32/passes: the 32-bit emitter

From the functions that the analysis found to C++: one C++ function for each, its instructions in the order of their addresses, for the ARM7TDMI (`v4t`), the ARM946E-S
(`v5te`) and the ARM11 (`v6k`). The analysis says what every jump means (`Site`); nothing is decided about control flow here.

| File | What it does |
|---|---|
| `function.cpp` | a whole function: labels, conditions, polls, the head with the landings, the rows of the table |
| `writer.hpp`, `writer.cpp` | operands, addresses, literals and places as expressions; what every group uses |
| `data.cpp`, `multiply.cpp`, `memory.cpp`, `block.cpp`, `branch.cpp`, `system.cpp` | the groups of instructions |
| `compare.cpp` | a comparison and the condition behind it as one expression |
| `facts.cpp` | what is worked out once for a program: relocated words, imports, flags, costs |
| `media.cpp`, `vfp.cpp` | the ARMv6 and VFP: packages of their own |
| `../passes/flow.cpp` | what an instruction does to the way through a function and to the flags: the one place that everything asks |
| `../passes/flags.cpp` | who reads the flags |
| `../passes/plan.cpp` | labels, landings, merged comparisons and polls, decided before the first line is written |
| `../passes/regions.cpp`, `../passes/time.cpp` | which memory an access goes to; what an instruction costs |
| `../passes/locals.cpp` | registers in local variables: the package `arm-speed` |

After ndskit's `recomp/emit.py` (MIT, `licenses/ndskit-MIT.txt`): the shape of the output, the liveness of flags, the rules for the base in a block transfer. Changed: calls go
through frames that the guest can leave (`A32_CALL`), landings are a `switch` and not host exceptions, flags are followed through calls and returns, comparisons merge with
conditions, time is counted, code may be loaded anywhere.

## What is implemented

Every state below ran in CI on Linux (x64 and arm64) and on Windows (`tests/legacy/arm/a32/scalar`, `flow`, `first`; `test_a32_alu*.cpp`), unless it says otherwise. The Android
compiler builds the headers, not the tool.

| Group | State |
|---|---|
| Data processing | all 16 in both states, with the shifter's carry; pc reads 8 (Thumb 4) further, 12 beside a shift by register, and aligned in Thumb's `adr` |
| Multiplication | `mul mla umull umlal smull smlal`; from the ARMv5TE on `smul smla smulw smlaw smlal` of halves, `qadd qsub qdadd qdsub`, `clz` |
| Single transfers | `ldr str` of words, bytes, halfwords, signed; all indexings; `ldrt` and its relatives as loads and stores; `ldrd strd`; `swp swpb`; `pld` is nothing |
| Unaligned addresses | the ARMv4 and v5 turn a word; `ldrh ldrsh` as each processor does; the ARM11 reads and writes what is there (`memory.h`) |
| Block transfers | all four modes, `push pop`, `^` in both meanings, the base in the list as each processor does; with `^` the ARM7TDMI moves the base of user mode |
| `movs pc, lr` and its relatives | the saved status register; in user and system mode, which have none, the ARM7TDMI sets the flags of the result |
| Branches | every `Site`: calls and jumps by name, through registers and memory; conditional ones; switches; returns; exception returns; both halves of a Thumb `bl`, also alone; veneers |
| Calls of helpers | a call of a function that is `bx rN` and nothing else is a call through that register. A `bl` with a table behind it (`Way::Switch` at a call) is the call and a `switch` over where the callee came back: the macros ran in a test by hand, the text of the tool is only compared |
| Status, coprocessors, system | `mrs msr` with any fields, saved status; `mrc mcr`, `mrc` into the flags; `svc`; the thread pointer of the ARM11 |
| `bkpt`, `cdp ldc stc mrrc mcrr` of coprocessors 14 and 15 | stop at run time with the address and the word, where the processor takes its undefined exception |

## The text

```
A32_FUNC(rom_08000234t) {
    switch (c.r[15]) {                      the landings: only when there are any
        case 0x8000241u: goto R_08000240;
    }
L_08000238: ;                               something jumps here
    // 08000238 cmp r0, #5                  options.comments. Nothing else stands for a comparison that is part of the next condition
    A32_POLL(6, 0x8000239u);                time: before the instruction that ends a block
R_08000238: ;                               where the guest comes back to when it was away in that poll
    if (c.r[0] < 0x5u) {
        goto L_08000250;
    }
    c.r[1] = c.r[1] + 0x1u;                 one statement
    {                                       several: names stay inside
        const uint32_t r = c.r[1] | c.r[2];
        ...
    }
}
```

Words for the context: `c.r[0]` to `c.r[14]`, `c.n`, `c.z`, `c.c`, `c.v`, `c.q`, `c.ge`, `c.tls`, and `c.r[15]` in the head alone. Everything else that is given `c` is a macro of
`code.h` or a function of `run.hpp` that sees all of it: `A32_LDR` and the other accesses, `A32_CALL`, `A32_CALL_KEY`, `A32_CALL_OPEN`, `A32_CALL_KEY_OPEN`, `A32_CAME_BACK_TO`, `A32_CALL_DONE`, `A32_CALL_CLOSE`, `A32_TAIL_KEY`, `A32_RETURN`, `A32_JUMP`, `A32_EXCEPTION_RETURN`, `A32_SVC`,
`A32_POLL`, `A32_SPEND`, `A32_MRC`, `A32_MCR`, `A32_UNDEFINED`, `A32_UNIMPLEMENTED`, `A32_SWITCH_MISS`, `a32_status`, `a32_set_status`, `a32_saved_status`, `a32_set_saved_status`, `a32_set_nzcv`,
`a32_user_register`, `a32_set_user_register`, `a32_has_saved_status`. The functions of `alu.h` see only their arguments.

A function is entered with `c.r[15]` = the key where the guest arrives; `A32_CALL` and `A32_TAIL_KEY` write it.

## Flags

A flag is written when somebody may read it before it is written again (`flags.cpp`). What counts as reading:

- a call of a function of this program: what that function reads, and what it hands back untouched and the caller reads later. Any other call, a jump to an unknown place, `svc`: all.
- a return: what the callers read after their calls. All four when nothing in the program calls the function, when its address stands somewhere in the program as a word (it may be
  called through a register), or when it ends in a comparison that nothing in it reads (a function that answers in the flags).
- a poll: nothing. An interrupt brings the status register back, and a thread that is switched away goes on at the same place, so a flag that nobody reads after it is not missed.

What could still go wrong: a function that is called by name here **and** from code that this program does not contain (an overlay, a CRO, code that the interpreter runs) which reads flags that it set in passing. `[cycles] all_flags = 1` makes every
call and return read all four.

`cmp`, `cmn`, `tst`, `teq` directly before the only reader of their flags become part of its condition, and so do Z and N of anything else that sets flags (`subs r2, r2, #1` and `bne`:
`if (c.r[2] != 0u)`).

## Time

| `safe_points` | |
|---|---|
| `none` | no polls, except after `msr` that writes the control byte |
| `loops` | `A32_POLL(1, target)` where a branch goes back, also into another function |
| `blocks` | one poll in each block, before the instruction that ends it, with the cycles of the block up to and with it. A branch that is taken, or an access that a condition lets through, adds its own with `A32_SPEND` |

The counts are those of the ARM7TDMI, for all three processors. `[cycles]` says what an access costs, wait states included:

| Name | Default | |
|---|---|---|
| `arm_s`, `arm_n` | 1 | the fetch of an ARM instruction, in sequence and not |
| `thumb_s`, `thumb_n` | 1 | the same in Thumb state |
| `word_s`, `word_n` | 1 | a word of data: the further ones of a block, the first one |
| `half_n` | 1 | a byte or a halfword of data |
| `internal` | 1 | a cycle without memory |
| `multiply` | 2 | how many of those a multiplication takes (1 to 4 by the multiplier's size, which is not known here) |
| `coprocessor` | 1 | the same for `mrc` and `mcr` |
| `io_ends_block` | 0 | 1: a block also ends before a load or store that is known to go to 0x04xxxxxx, and before `mrc` and `mcr`, so that the console sees the right time. 2: also before one whose address is not known |
| `all_flags` | 0 | see above |

The first seven take the top byte of the address behind them, for one memory: `thumb_s_08 = 2`. For the Game Boy Advance with the wait states that games set (`WAITCNT` 0x4317), without its prefetch buffer:
`arm_s_08 = 4, arm_n_08 = 6, thumb_s_08 = 2, thumb_n_08 = 4, word_n_08 = 6, word_s_08 = 4, half_n_08 = 4`, and for its work RAM at 0x02 `arm_s_02 = 6, arm_n_02 = 6, thumb_s_02 = 3, thumb_n_02 = 3,
word_n_02 = 6, word_s_02 = 6, half_n_02 = 3`.

## Landings

The keys of `CodeFunction::landings`, and with `landings = "all"` every place where the guest can leave and come back: after each call and system call, after `msr` and `mcr`, and every poll. Each is
a row of the table with the function's name and a `case` at its head. A place that is a landing and has a poll before it is entered behind the poll: that block's cycles are not charged a second time
(and not at all when the guest came back there from a call whose host frame was gone).

## Accepted and ignored

- What user mode may not touch: `ldrt` and its relatives are ordinary accesses. `pld` does nothing.
- C after a multiplication on the ARM7TDMI: it stays as it was; the processor leaves a value that ARM calls meaningless.
- The cost of ARM946E-S and ARM11 instructions is that of the ARM7TDMI.

## Missing

- `ldm` and `stm` without registers and the other words that `decode/README.md` lists as refused.
- Programs of the ARMv6 that run with `setend be`.
- 32-bit titles of the Switch (`v8a32`).

## Tests

| Test | What it checks |
|---|---|
| `test_a32_alu.cpp` | the shifter for every amount from 0 to 255, sums, saturation and halves over 28 edges, against a second way to compute them |
| `test_a32_alu_memory.cpp` | every access at every alignment, for the three architectures and both memories; what reaches the console's registers |
| `a32/scalar` (`v4`, `v5`, `v6`) | 203 hand-worked cases of one or a few instructions, 169 to 193 for each processor: registers, flags, memory, and everything else unchanged; 196 functions that ask each condition after each kind of instruction, over 484 inputs each; what is refused at run time |
| `a32/scalar/text.cpp` | the text: flags that nobody reads are not written, merged comparisons, literals, costs, landings, relocatable code, sites that the analysis seldom gives, labels |
| `a32/flow` (six tests) | calls, returns, loops, switches, veneers, tail calls, flags as results, exception returns, recompiled with each kind of safe point and with and without landings. Every poll delivers an interrupt; with landings the host's stack is dropped at two of three polls, at every system call and in a host function. Cycles of whole functions, counted by hand; a jump table that was changed stops |
| `a32/first` | the first guest: a jump table given by an option, a system call, both memories |
| `a32/single_step`, `a32/random`, `a32/roms` | against others: instructions that were recorded, an interpreter beside 7,600 random functions, test images of the Game Boy Advance. [Their page](../../../../../tests/legacy/arm/suites/a32/README.md) |
