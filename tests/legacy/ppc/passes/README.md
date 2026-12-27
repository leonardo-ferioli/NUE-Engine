# Registers in locals: the tests

What is tested: [src/legacy/ppc/passes](../../../../src/legacy/ppc/passes/README.md). Except for the last two rows every guest is recompiled twice, as the programs `plain` and `fast`, without the passes
and with all six options, for the 750 family and for the Cell. Both run in one test, on memory of their own.

| Test | What |
|---|---|
| `nue_test_legacy_ppc_passes_every_750`, `_cell` | a function for each instruction that the recompiler translates (`every_make.hpp` asks it, so the list grows with it), with scratch registers, with one register for all operands, and with registers of the caller that it saves in the usual ways. On random numbers and edge values: what it leaves in memory, and r13-r31, f14-f31, v20-v31, CR2-CR4 have to be the same |
| `nue_test_legacy_ppc_passes_wild_750`, `_cell` | 72 functions made at random (`wild_make.hpp`) in four levels: loops, branches, calls by name, through pointers, system calls, four ways to save registers; half of them take and give registers of their own choice. An interrupt comes at every loop and every function and overwrites every scratch register. Results, memory, what the system calls were asked, the number of functions entered and the caller's registers are compared |
| `nue_test_legacy_ppc_passes_some_750`, `_cell` | the same functions with `non_volatile_as_local`, `xer_as_local` and `elide_return_lr` only, and with the other three only |
| `nue_test_legacy_ppc_passes_lost_750` | whether the row above would notice a mistake: every copy between a local and the context in the code of its `fast` is left out in turn (`lose_copies.cpp` gives each a number), and the functions run again. Not all are missed: a copy is also made for a callee that reads the register on another way than the one it takes |
| `nue_test_legacy_ppc_passes_ways_750`, `_cell` | functions with results worked out by hand (`ways/`): calls in loops, recursion, arguments on the stack, host functions that lose every scratch register and call back; r31 as a parameter through a function that does not know of it, results in r30, r5, CR0 and CA, two functions with one end, LR read after a call; the save helpers, `alloca`, a variable whose address goes out, a function that ends in a call that never returns; CR2-CR4, `mfcr`, `lwarx`, SO; f30 and f31 with both halves, six divisions in four rounding modes, a variadic function; what the hooks for system calls and traps find. Then all of it again with interrupts |
| `nue_test_legacy_ppc_passes_first_*`, `_twice_*`, `_flat_*`, `_relocatable` | the guests of `first/`, `flow/twice_*` (`setjmp`, threads over fibers), `flat/` and `relocatable/` with every option on, against the tests they have |
| `nue_test_legacy_ppc_passes_text` | the reader line by line; every instruction's text against the table of the instructions, which kept.cpp trusts; what is copied, dropped and left alone in small programs; which registers a function gives back |

The generator only writes programs that have one meaning. It does not read, for instance, a register that a call through a pointer may have lost, nor does it add two different NaNs.
