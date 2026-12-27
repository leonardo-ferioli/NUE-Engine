# a32: the ARMv6 instructions of the ARM11

What the processor of the Nintendo 3DS has beside the ARMv5TE and floating point: instructions on parts of a register, exclusive loads and stores, the processor's state. The decoder is
`a32/decode/media.cpp`, the emitter `media.cpp` in this folder, and what the text calls is `include/nue_legacy/arm/a32/media.h`: one function for each instruction, pure, over plain integers.

| Group | ARM | Thumb | In the text |
|---|---|---|---|
| Extension | `sxtb sxth uxtb uxth sxtb16 uxtb16`, turned by 0, 8, 16, 24; the same with an addition (`sxtab` ... `uxtah`) | `sxtb sxth uxtb uxth` | `c.r[0] = c.r[1] + a32_sxtb(a32_ror(c.r[2], 16));` |
| Order of bytes, packing | `rev rev16 revsh`, `pkhbt pkhtb` with their shift | `rev rev16 revsh` | `a32_pkhbt(c.r[1], c.r[2] << 16)` |
| Saturation | `ssat usat` with their shift, `ssat16 usat16` | | `a32_ssat(c.r[1], 8, c.q)` |
| Parallel addition and subtraction | `add16 asx sax sub16 add8 sub8`, each as `s q sh u uq uh`; `sel` | | `a32_uadd8(c.r[1], c.r[2], c.ge)` |
| Sums of differences | `usad8 usada8` | | `c.r[3] + a32_usad8(c.r[1], c.r[2])` |
| Dual multiplication | `smlad smlsd smuad smusd smlald smlsld`, and with `x` | | `a32_smlad(c.r[1], a32_ror(c.r[2], 16), c.r[3], c.q)` |
| Upper halves | `smmul smmla smmls`, and with `r`; `umaal` | | `a32_smmla(c.r[1], c.r[2], c.r[3], 0u)` |
| Exclusive access | `ldrex strex` of words, bytes, halfwords and pairs, `clrex` | | `A32_LDREX(a)`, `A32_STREX(a, v)`, `A32_CLREX()` |
| Processor state | `cps cpsie cpsid srs rfe`, `setend le` | `cpsie cpsid`, `setend le` | `A32_CPS(clear, set)`, `A32_SRS(mode, offset, moves)`, `A32_RFE(a)` |
| Hints | `yield wfe wfi sev`; the others are `nop` | | `A32_WAIT()` |

None of them touches N, Z, C or V, except `rfe`, which brings the whole status register. Q is only ever set. GE is written by the plain parallel instructions (`s`, `u`) and read by `sel`. Both are
fields of the context and are always written: the passes follow only the four flags, and the compiler drops what is written twice in one function.

For the pass that puts registers into locals (`passes/locals.cpp`): the functions `a32_*` of the first seven rows see their arguments and nothing else. `A32_LDREX`, `A32_STREX` and their relatives,
`A32_CLREX`, `A32_ALIGNED` and `A32_WAIT` use the context but none of its registers and flags, like `A32_LDR`; `A32_ALIGNED` leaves the function when it stops. `A32_CPS`, `A32_SRS` and `A32_RFE` see all of
it, and `A32_CPS` may exchange r8 to r14.

## Exclusive access

The load remembers address, size and value in the context, and the store is a compare-and-swap of that value on the host. It answers 1 and writes nothing when no load came before, when the last one was
of another address or size, when `clrex` or another store came in between, or when the memory holds another value. So it is safe between host threads, whatever they run: two guest threads, or a guest
and a host function that uses the same `__atomic` operations.

- **Different from the console**: the ARM11 watches the memory, and refuses the store also when somebody has written the *same* value in between. Here that store is made. Dynarmic does the same.
- The order: the load is an acquire, the store a full barrier when it is made. The console promises neither; its programs write barriers.
- An address that is no multiple of the size stops the guest (`A32Stop::BadAlignment`, with the address of the instruction and that of the data), as the processor aborts there.
- `swp` and `swpb` still exist on the ARM11 and are one exchange on the host (`memory.h`).
- Paged memory works as well (`A32_MODEL Pages`), without the compare-and-swap: one processor, and nothing comes between. The tool gives ARMv6 programs flat memory.

The barriers of the ARMv6 are writes to coprocessor 15, so they reach the console's `coprocessor_write`. `a32_barrier(cp, op1, crn, crm, op2)` in `media.h` knows the three that user mode may make
(`c7, c10, 4`, `c7, c10, 5`, `c7, c5, 4`), does them and says so; a console asks it first. `a32_default_host()` does not: it stops at every write to a coprocessor.

## Processor state

Programs of the Nintendo 3DS run in user mode, where `cps` does nothing and the other two make no sense, so all this is for code that brings its own handlers. `cps` changes mode and masks
through `a32_set_status`, with the banks of r13 and r14, and then lets a waiting interrupt in (`A32_POLL`), like `msr`. With `landings = "all"` that poll is left to the next safe point, because the place
behind `cps` is no row of the table. `srs` stores r14 and the saved status onto the stack of any mode. `rfe` loads both, sets the state (ARM or Thumb) from the word, and tells `host->exception_return`.

`yield`, `wfe` and `wfi` spend the whole budget: the next safe point polls, and other threads get their turn. A loop that waits this way ends at its first time round when `safe_points` is `loops` or
`blocks`; with `none` there are no safe points. `sev` does nothing: who waits looks again anyway.

## Refused

In the decoder, with a reason that the message of the analysis repeats:

| Word | Because |
|---|---|
| pc as any register of these instructions (except where it stands for "nothing is added") | no value is the right one |
| `smlald`, `smlsld`, `umaal` with both halves in one register | |
| `ldrexd`, `strexd` of an odd register, or of lr and pc | |
| `strex` whose answer goes into its address or its value | |
| `cps` that changes nothing, or names masks without a direction; a mode that the processor does not have (0x16 came with TrustZone) | |
| **`setend be`**, in both states | loads and stores of the text are little-endian. No title is known to use it |
| bits that should be one or zero and are not | later processors use that space, and data seldom has them right |

## Accepted and ignored

- The A bit of `cps` and of the status register (aborts that come late): here none do, and it reads as 0.
- The E and J bits of a status register that `rfe` loads: a return to big-endian code would go on little-endian.
- What `srs` and `rfe` do in user mode is open in ARM's manual: `srs` stores the status register itself, `rfe` changes only flags, GE and Q.

## Missing

- Nothing of the instructions above. `A32_CPS` is no landing (see above): `places()` in `passes/plan.cpp` would have to name it beside `msr`. The costs of `safe_points = "blocks"` (`passes/time.cpp`) count each of them as one fetch, also the multiplications and the exclusive accesses.

## Tests

`tests/legacy/arm/test_a32_media*.cpp` and the guest in `tests/legacy/arm/a32/media`. All of them ran in CI (`legacy-arm`) on Linux (x64 and arm64) and on Windows. The Android job has not seen `media.h`: only recompiled code and the tests include it, and it builds neither.

| Test | What it holds against what |
|---|---|
| `test_a32_media.cpp` | 82 functions of `media.h` over 3,744 inputs each (all threes of the 14 edges, and 1,000 at random), result, Q and GE, against a second model (`model.hpp`) that reads the text of an instruction and works lane by lane in 64 bits; both against known answers: four of Dynarmic's cases and 16 worked out by hand |
| `test_a32_media_exclusive.cpp` | what makes a store fail, in four sizes and both memories; two host threads that count a million each in one place, in four sizes; a lock with `swp` |
| `test_a32_media_decode.cpp` | 808 words, some for every row that the ARMv6 added, against the texts of LLVM's disassembler (23.1; `make_words.py`); 1,504 words beside them that are none, or are refused; every halfword of Thumb; reasons; the fields of the records |
| `test_a32_media_text.cpp` | the statements of each group; that all 808 words become something; `setend be` refused by name |
| `a32/media`, five cases | the whole tool: `arithmetic` 192 instructions as functions of a recompiled program over the same inputs, everything else unchanged; `exclusive` and `counting` the same for `ldrex` and `strex`, two host threads in recompiled code, with the lock of ARM's manual (`wfene`, `strexeq`) and an old one (`swp`); `state` hints, `cps`, `srs`, `rfe` in the modes and stacks they name; `exceptions` an interrupt handler with `srsdb`, `cpsid`, `rfeia` that leaves no trace, from both states, and a `strlen` with `uadd8` and `sel` |
