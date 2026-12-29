# a64/emit: the 64-bit emitter

From the functions that the analysis found to C++: one C++ function for each, its instructions in the order of their addresses, for the Cortex-A57 of the Switch with the atomics of ARMv8.1 and
`ldapr`, which late SDKs carry. The analysis says what every `ret` and `br` means (`Way`); nothing is decided about that here.

| File | What it does |
|---|---|
| `function.cpp` | a whole function: which words are reached, labels, the way in and out, resume points, its row of the table |
| `writer.hpp`, `writer.cpp` | operands, places, jumps as text; what every group uses; `translate`, over all functions of a module |
| `values.cpp` | what a register is known to hold, and which bytes of the image are as good as numbers |
| `integer.cpp`, `memory.cpp`, `atomic.cpp`, `flow.cpp`, `system.cpp` | the groups below |
| `float.cpp`, `simd.cpp`, `simd_*.cpp` | floating point and Advanced SIMD: packages of their own |
| `../decode/reserved.cpp` | combinations of fields that match a pattern of the table and are no instruction |

What the text uses is in `include/nue_legacy/arm/a64/`: `code.h` (macros), `integer.h`, `crc.h`, `memory.h`, `atomic.h`. All of it is written for NUE; the table of instructions is dynarmic's
(`third_party/dynarmic`).

## What is implemented

| Group | State |
|---|---|
| Integers | `add sub adds subs` with immediate, shifted and extended operands; `and orr eor ands bic orn eon bics`; `adc sbc adcs sbcs`; `movz movk movn`; `adr adrp`; `sbfm bfm ubfm` and `extr`, under all their names; `ccmp ccmn`; `csel csinc csinv csneg`; `madd msub`, the long forms, `smulh umulh`; `udiv sdiv`; `lslv lsrv asrv rorv`; `clz cls rbit rev rev16 rev32`; `crc32` and `crc32c` of every width |
| Loads and stores | general registers in every width and addressing mode, with sign, pairs, `ldpsw`, `stnp ldnp`, literals, `sttr ldtr`; vector registers from B to Q the same way, as bytes, with the rest of the register cleared; `prfm` is nothing; `dc zva` clears 64 bytes |
| Atomics | `ldxr stxr ldaxr stlxr` of 1 to 8 bytes and `ldxp stxp ldaxp stlxp`, `clrex`; `ldar stlr`, `ldlar stllr`; `ldadd ldclr ldeor ldset ldsmax ldsmin ldumax ldumin swp cas` in every width and order, `casp`; `ldapr` |
| Flow | `b b.cond cbz cbnz tbz tbnz bl blr br ret`; every `Way`; a call with a data word behind it; stubs of imports; calls that do not come back; resume points; loops that wait for another thread |
| System | `svc brk udf`; hints; `dmb dsb isb`; `mrs msr` of `tpidr tpidrro nzcv fpcr fpsr cntpct cntvct ctr dczid` here, of all others through `A64Host`; the cache operations of a program |

Not a row of these groups is left without an answer: `test_a64_decode.cpp` has a word for each of the 681 rows of the table, and the guests below run every row of the first three groups.

## The text

```
A64_FUNC(main_71000) {
    [[maybe_unused]] const uint64_t link = c.x[30];     only where the analysis said ReturnOrGo
    {  // 71000 a9be7bfd STP/LDP                         options.comments
        const uint64_t a = c.x[31] - 32;                 names stay inside their block, so that a goto never crosses one
        A64_STORE64(a, c.x[29]);
        A64_STORE64(a + 8, c.x[30]);
        c.x[31] = a;
    }
L_71010: ;                                               something in the function goes here
    {
        c.x[8] = A64_IMAGE(main, 0x9C4010ull);           adrp, and the add behind it
    }
    {
        A64_CALL(main_72340, A64_IMAGE(main, 0x71018ull));
    }
    ...
```

- `adrp` and `movz` begin a value that is followed up to the next label, call, system call or wait: through `add`, `sub`, `movk`, `mov`, and into the address of a load or store. The instructions need not
  stand together.
- A load from a part of the image that nobody writes, and that no relocation and no import touches (`Facts`), is a number in the text. A port that changes such bytes in memory does not change the code.
- Words that nothing gets to are left out, and a note counts them. A word that is reached and is no instruction is a problem, `f: no instruction at 71020 (C4001234)`; behind a call it is a note and stops
  at run time, because callees that never come back leave such words behind them. `udf` is a stop that somebody wrote.

### Resume points

A function that has some (landing pads, returns of `setjmp`: `CodeFunction::resumes`) stands in a `try` block inside a loop. `A64Resume` is caught when its target is one of the function's and the
restored stack pointer is **below** the one the function was entered with, and the function goes on at that label. Not at or below: when a function calls itself, the activation inside is entered with exactly
the stack pointer that a point of the outer one restores. Only a function that never moves its stack pointer compares with `<=`. Jumps to such a point from the same activation (a `longjmp` that a
compiler put into the function) do not throw. Tail calls and jumps out leave the block first, so that they do not grow the host's stack. A function without resume points has none of this.

### Who sees the context

For whoever keeps registers in local variables (`../passes`): the text names `c.x[0]` to `c.x[31]`, `c.v[0]` to `c.v[31]`, `c.n c.z c.c c.o`, `c.tpidr c.tpidrro c.fpcr c.fpsr c.exclusive_bytes`. Beside these,
`c` as a whole is given to

- everything that lets others run or leaves: `A64_CALL`, `A64_CALL_INDIRECT`, `A64_CALL_OVER_WORD`, `A64_TAIL`, `A64_JUMP`, `A64_RETURN_BY`, `A64_SVC`, `A64_SPIN`, `A64_STOP`, `A64_SWITCH_MISS`, `A64_READ_REGISTER`,
  `A64_WRITE_REGISTER`, `A64_TICKS`, and `return`;
- functions that touch flags only: `a64_adds`, `a64_subs`, `a64_ands`, `a64_set_flags` write them, `a64_flags` reads them;
- `a64_load_exclusive`, `a64_store_exclusive`: the reservation; `a64_set_fpcr`: `fpcr` and the limits of floating point.

## Differences from the console

- **A store exclusive compares values.** It goes through when memory still holds what the load exclusive read, also when somebody changed it and changed it back in between. The processor would refuse;
  code that depends on it (a list whose heads come back, without a counter beside them) is wrong with `cas` too, and SDKs use both. The reverse does not happen: no store goes through over another value.
  Because of this a plain `stxr` is an acquire here: after `ldaxr` it may be the store that sees a lock free that others had in between (on an ARM machine the test of the lock lost counts without it).
- **Ordered accesses are sequentially consistent** (`ldar stlr ldaxr stlxr` and the atomics with acquire or release). The console orders `stlr` before a later `ldar`; an acquire and a release of C++ do
  not. `ldapr` may pass an earlier `stlr`, and may here. `dmb ishld` is an acquire fence, `dmb ishst` a release fence, the others full ones.
- **A load or store of 16 bytes** is one access only as `ldxp`/`stxp` or `casp`; the A57 promises no more for `ldr q` and `ldp`.
- `ldxp` of 16 bytes writes its memory with what it read (`cmpxchg16b` on x64): on a page that cannot be written it faults.
- A reservation also ends at a system call, as it does with an exception, and not at a switch of threads that the host makes by itself: the comparison finds what that thread wrote.
- `wfe`, `wfi` and `yield` let another thread run and go on (`A64Host::spin`); `sev` does nothing. Code always waits in a loop around `wfe`.
- `ctr_el0` says 64-byte lines and `dczid_el0` 64 bytes, as the A57 does; a port can define `A64_CTR_EL0` and `A64_DCZID_EL0` before.

## Accepted and ignored

`prfm`; the hint in `stnp ldnp`; the missing rights in `sttr ldtr`; `dc cvac cvau cvap civac`, `ic ivau`; hints that this processor does not have (`bti`, `paciasp`), which are `nop` for it too.

## Refused, by name

- A base register that is written back and also moves, a pair loaded into one register, a store exclusive whose result is its address or its value: the manual leaves the outcome open.
- `dc ivac isw csw cisw`, `ic iallu ialluis`: for the kernel. They stop the guest as an undefined instruction, with a note from the tool.

## Missing

- Code that the guest writes at run time (`ic ivau` is ignored, and nothing is translated then): the recompiler sees only what is in the file. A title with a compiler of its own does not run.
- Instructions after ARMv8.1 other than `ldapr`: pointer authentication in branches and loads, memory tagging, SVE. They are refused as unknown words. The Switch does not have them.
- `mrs` and `msr` of registers that only a kernel has go to `A64Host`, whose default stops.

## Tests

All of them run in CI (`legacy-arm`) on Linux and Windows with x64 processors and on Linux with an ARM one; the Android compiler builds the library.
No game has been through this emitter.

| Test | What it checks |
|---|---|
| `test_a64_decode.cpp` | a word for each row of the table, chosen where Capstone agrees; words of data and 28 reserved forms; every logical immediate counted; where branches, addresses and literals point; the first words of a small executable |
| `test_a64_integer.cpp` | flags of sums over 22 edges against wider arithmetic, division, bits and bytes, both checksums with their published answers |
| `test_a64_integer_memory.cpp` | exclusives of every width, alone and lost; every atomic over 14 edges; four threads |
| `test_a64_integer_text.cpp` | the text: addresses and numbers followed and forgotten, constants, refusals, unknown words, resume points and no trace of them where there are none |
| `a64/scalar` `scalar`, `memory`, `sequences` | 1636 functions of `cases.inc`, each with 16 states of the processor: registers, flags, vector registers and memory are what a model of the manual says (`model.py`). 250 of them are sequences of up to 18 instructions with branches |
| `a64/scalar` `native` | the same functions run by the machine itself, on Linux with an ARM processor: the expected results are the processor's |
| `a64/scalar` `flags calls returns relocate system` | functions written by hand: all conditions, a million tail calls, calls through tables, one image at two addresses, system registers, stops |
| `a64/scalar/ways` | an analysis written by hand: each `Way`, jump tables, a word behind a call, stubs, waits, `longjmp` through twenty frames of guest and host, seven activations with the same resume point |
| `a64/atomic` | four threads on one counter by exclusives, `ldadd`, pairs and `casp`; on neighbouring bytes; behind a lock; Dekker's entry; what two threads may see of each other, with a function beside it that lacks the order and does see it wrong (the test counts as skipped on a machine where that never happens); a wait that another thread ends |
| `a64_bad_*` | the recompiler fails on an unknown word, a reserved form and a refused instruction, and names each |
