# Registers in locals

A recompiled function works on a structure, the context, that every other function sees. So the C++ compiler has to write each register there before each call and read it back
afterwards, whether or not anybody looks. The passes in this folder rewrite the text of the functions: registers become local variables, and the context gets and gives only what the other
side reads. The structure itself never changes, so a bridge is compiled once for games with and without them.

`improve()` (`improve.cpp`) is called with the text of every function before it is written. Six options of `[main]` ask for it, each alone or together with others, all off by default:

| Option | What stays in locals |
|---|---|
| `volatile_as_local` | r0, r3-r12, f0-f13, v0-v19. And loads and stores of a function's own frame become ones that the C++ compiler may join and drop (`PPC_STACK_*`), when no address in it goes anywhere |
| `non_volatile_as_local` | r14-r31, f14-f31 (both halves), v20-v31. Functions no longer save and restore them; the compilers' helpers that do it are written out where they were called, so `PPC_ENTER` and `PPC_LOOP` do not see them |
| `cr_as_local` | CR0-CR7. The saves of CR2-CR4 go too |
| `xer_as_local`, `ctr_as_local` | XER, CTR |
| `elide_return_lr` | none: a store to LR that nobody reads, such as the one before `blr`, is left out |

r1, r2 and r13 stay in the context on every console. So does everything in functions that are flat, that call one of `save_context`, that are one of `restore_context`, that hold an `rfi`,
or in which the reader finds something it does not know. The tool says how many of each there are.

## What is assumed, and what is not

**Between functions of the program that call each other by name nothing is assumed.** The passes find for each function what it reads before it writes it, what it changes, and what its
callers read afterwards, over the whole program. A hand-written function may take a parameter in r31, return a number in r11, CR0 or CA, or leave a register alone that the convention
lets it lose, and its caller may count on it.

**Which registers a function gives back is followed, not believed** (`kept.cpp`): from its start along every way, with what is known of the stack pointer and of what lies in the frame.
Only when the number of the caller is back at every end, and nothing has looked at it in between, are the saves and restores left out. A function that ends in code it shares with
another, or that changes r30 for its caller, keeps its saves, and its callers put their own number into the context for the time of the call (`his_r31` in the text).

**A call through the table follows the calling convention**: pointers, imports, `host_functions`. The one who is called may read r3-r11, f1-f8 (f1-f13 on the Cell), v2-v13 and CR1, and
gives r3, r4, f1 (f2 on the Cell), v2. This is widened by what the program itself shows: when a function whose address lies somewhere in the program reads r12 or CR5, every call through a
pointer passes it; when some code reads r5 after such a call, those functions leave it there. A function that takes r31 from its caller cannot be served that way: the tool names those whose
address is taken.

What comes out differently. The first two are things that no compiler counts on:

- `mfcr` shows of CR0, CR1 and CR5-CR7 what the function itself has put there, and not what a function it called left. Every save of CR2-CR4 reads all eight fields, and the
  numbers of all callers would have to be carried around for it.
- An argument register that a function stores in its frame before it has called anybody counts as an argument: r5 left over from an earlier call does not arrive. Variadic functions
  store all of them, given or not.
- The guest's stack no longer holds the registers that nobody saves there. What walks it finds the chain and the return addresses. An unwinder that restores registers would not
  work, and does not without the passes either.
- With `volatile_as_local` the stack has to be memory: a stack at or above `slow_above` would be reached without the hooks.

## What a hook finds in the context

The bridges rely on this. "Finds" is what is right in the context when the hook is called; anything else there may be an older number.

| Hook, or macro | It finds | It may change |
|---|---|---|
| every one | r1, r2, r13, LR as the last call left it, FPSCR, MSR, the reservation, GQRs, VSCR and the other fields that are no registers of this table | those |
| `syscall` (`PPC_SYSCALL`) | r0, r3-r12, whoever set them; of f0-f13, v0-v19, CR0, CR1, CR5-CR7, XER and CTR what the function that holds the `sc` has set | all of these: the code reads them again. Not r14-r31, f14-f31, v20-v31, CR2-CR4: they are the caller's and may be anywhere, so a hook that reads or writes them gets and changes an older number |
| a host function in the table | the arguments: r3-r11, f1-f8 or f1-f13, v2-v13, CR1, and the stack | every scratch register; it gives r3, r4, f1, v2 |
| `trap` | r0, r3-r12, f0-f13, v0-v19, CR0, CR1, CR5-CR7, XER, CTR as far as this function has set them and still needs them | nothing |
| `poll` (`PPC_LOOP`), `enter` (`PPC_ENTER`), `msr_changed` (`PPC_MSR_CHANGED`) | nothing of the registers | `downcount`, `attention`. A bridge that runs guest code in there, an interrupt handler, puts back r0, r3-r12, f0-f13, v0-v19, CR, XER, CTR and LR in the context as it found them. It has to do so without the passes too, when the registers are nowhere else. The locals of the interrupted function are out of its reach |
| `load`, `store`, `pipe_full`, `mfspr`, `mtspr`, `timebase`, `store_conditional` | nothing | nothing. If they run guest code: as above |
| `rfi` | everything: a function with an `rfi` stays in the context | everything |
| `stop` | LR | it does not return |

A host function that needs all registers of the guest, as `OSSaveContext` does, belongs in `save_context`: then the function that calls it stays in the context. The numbers of functions further up
are in their locals, on the host's stack, where a switch of fibers leaves them alone. `ppc_resume` goes back to a function that stays in the context, so it finds what it saved.

The other way round: whoever calls a guest function from the host (`call750`, `call_cell`) writes the arguments into the context and reads r3, r4, f1 there, as before. CR0, CTR, r5 and so
on are what they were or something else.

## How it works

| File | What it does |
|---|---|
| `registers.hpp` | sets of registers; what the calling convention of each processor says; the text of copies |
| `line.cpp` | one line of generated code: what it reads and writes. **A new helper that takes `ctx`, or a new `PPC_` macro, has to be named here**, or the functions that use it stay in the context |
| `body.cpp` | a function as a graph: straight runs of lines, and between them the lines where others see the registers |
| `operands.cpp`, `frame_state.hpp`, `kept.cpp` | the instructions of a function followed from start to end: what it gives back, and by which instructions |
| `saves.cpp` | the text without those. Which lines belong to an instruction is learnt from the translator, by the comments it can write |
| `flow.cpp` | who reads what, over the whole program, until nothing changes; from it, the copies at each place |
| `rewrite.cpp` | the new text |

Two things in the new text are there for the C++ compiler. General registers are read as `uint32_t(r3.u64)`, because clang keeps a union that is read by halves as two variables, and
the store of two halves makes the callee's load wait. And to the compiler a division has nothing to do with the mode of the host, so before and after a change of the rounding mode, or a call
of a function that makes one, the floating-point numbers that are read later go through an empty `asm`: what was computed before is computed before, and nothing begins early. The same is done
where the Cell's two units take turns (`disableFlushMode()`, `ppc_vectorFlushMode()`), there only in the case that the host really changes, because those lines stand in every loop.

## Where it comes from

The Xbox 360 recompiler has passes for the same options (`src/legacy/x360/recomp/{volatile_locals,nonvolatile_context,whole_registers}.cpp`). The idea of working on the
text, the split into what is read for certain and what the convention allows, and the whole registers are theirs. These here are written anew: that recompiler leaves saves out by the shape of
their text and believes the convention for r14-r31, and its register sets are the Xbox 360's.

## State

By tests that ran in CI on Linux x64, Linux ARM64 and Windows x64 (`legacy-ppc`, run 52060139263), for the 750 family and for the Cell: all six options together, and three of them without the
other three, on every instruction that the recompiler translates, on functions made at random and on hand-written ones, against the same functions without the passes. What each test does is in
[tests/legacy/ppc/passes/README.md](../../../../tests/legacy/ppc/passes/README.md). This is a tool of the development machine: on Android nothing of it runs, and its output was not compiled there.

Not covered by a test: each option entirely alone; a relocatable program for the Cell; a program of real size. So nobody has measured how much faster a game becomes, nor the time and the memory that
the passes take for millions of instructions.

Not there: the pass of the Xbox 360 that joins `lvlx` and `lvrx`; here the AltiVec instructions do that themselves (`recomp/vector_pairs.cpp`).
