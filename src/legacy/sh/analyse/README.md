# What in a flat SuperH image is code

Part of `nue_sh_recomp`. In: a program (`nue_legacy/sh/program.hpp`), a list of flat images with what the project knows about them. Out: `Analysis` ([analysis.hpp](analysis.hpp), the contract with the emitter):
functions with their blocks, labels, jump tables and resolved calls, the literals that change, the bytes that the translation is made from.

Nothing in an image says where a function begins, and data lies between the code: literals behind every function, a table behind every switch. So the analysis follows what is certain and guesses only at what is left.

```
 seeds.cpp         entry, configuration, list  ->  follow a function (walk_build.cpp)  ->  what it calls and jumps to  ->  ... until nothing is new
                                                     |  walk.cpp       lines of code, slots, calls that do not come back
                                                     |  constants.cpp  what registers hold, over the whole function
                                                     |  tables*.cpp    jumps that choose
 labels.cpp        every label must be found from its address alone: code that lies elsewhere becomes a function
 seeds_guess.cpp   vectors, addresses in literals and data, frames between functions  ->  back to the top
 analysis.cpp      literals.cpp, used.cpp, report.cpp, labels_idle.cpp: what the emitter gets
```

| File | What |
|---|---|
| `analysis_map` | one section: its instructions, decoded once, and the role of every halfword |
| `walk`, `walk_build` | one function: followed, its registers looked at, its indirect jumps resolved, followed again |
| `constants`, `constants_step` | values of registers: numbers, and "scale times something, plus a number" with where the something comes from; what a comparison says about it; what the function put on its stack |
| `tables`, `tables_hitachi`, `tables_gcc`, `tables_asm` | the shapes of jump tables, on values and not on sequences of instructions |
| `seeds`, `seeds_guess` | all functions of the program |
| `labels`, `labels_idle` | where functions are entered and by whom they are found; loops that wait |
| `literals`, `used`, `report` | pool words that the program writes; the bytes behind the hash of a section; coverage and `write_analysis` |
| `modes` | FPSCR.PR and SZ, a package of its own |

## Covered

| | |
|---|---|
| Implemented | both processors. Delayed jumps, a slot that is a target too, literals in a slot (SH-2: they count from the destination), far `jmp`, `jsr`/`jmp`/`bsrf`/`braf` with a known register, also when it was loaded a hundred instructions before (r8 to r14) or in the function that jumped here, one of two values |
| Jump tables | Hitachi's switch (16 and 32 bits from the `braf`), its library's address tables and shift ladders; GCC's `casesi` with 8 and 16 bits, signed or not, from the `braf` or from the table, and with addresses; the bound from `cmp/hs`, `cmp/hi`, `cmp/ge`, `cmp/gt` (also before a jump over a far default, reloaded from the stack, on an index that is scaled, moved or widened) or from an `and`; a `jmp` behind a pool, and one `jmp` for several switches; word tables of translated 68000 code, address tables without a bound near the jump, records, runs of `bra`, a jump into the middle of straight code; entries through another view of the memory |
| Functions | entry, configuration, list; calls and tail calls (a far `jmp` to a stack frame is one); SH-4 handlers at VBR + 0x100, 0x400, 0x600 and the SH-2's vector table, when the value of VBR is seen; addresses in literals, on the way to memory, computed by position-independent code, in tables of addresses, alone in data; stack frames between functions; addresses put in PR or SPC by hand |
| Problems | a function that somebody named, or that code calls, which is no code, runs into data or a word that is no instruction, out of its section, or has a jump in a slot; an entry or a name outside of the program. The address is the function's, the text says where |
| No problem | code behind a call that does not come back: it ends there (`GuestFunction::nowhere`). An indirect jump that nobody understands: a `braf` can land on every instruction of its function, a `jmp` is a tail call through the function table |
| Not looked at | the bank of r0 to r7 after a write of SR (values are kept, and every use of one is checked when the program runs); a store through a pointer that is not known, which might change a literal: `changing_literals` or `literals_change` in the configuration |

## Decisions

- **Shapes of values, not of code.** A switch is recognised by what the register holds at the jump ("0x06004040 + the signed 16 bits at 0x0600403C + 2 * i, and i is 2 at most"). The order of the instructions, the registers, a slot, the
  stack and a detour over a `bra` make no difference.
- **A wrong guess costs a lookup, never a wrong jump.** Targets, tables and idle loops are checked by the generated code. A guessed function has to be without a flaw, with everything it calls, or none of it stays.
- **What a name is worth.** A number points at a function when the code loads or stores it, or its neighbours are such numbers too, and the place is behind a jump that leaves, behind data, or a stack frame; otherwise, or when the
  number is alone in data, the code there must be eight instructions long and decode to the end. Texts and tables of addresses are refused whatever they decode to, and so is a line that only runs into the next
  function.
- **Labels are found by address.** `FunctionTable::containing` takes the last function that begins at or before an address. `labels.cpp` gives each label to that function, or makes the code a function, and at the end looks for every
  label the way the run time does.
- **`idle_if`.** A loop that looks through a pointer is idle only if that is main memory; a device's register can change with time alone. The analysis says which registers to ask about.
- **Size of a function**, when somebody states it, is only used where one of its jumps is not understood: then what lies inside and nobody reaches is code of the function.

## Tests

`tests/legacy/sh`, for both processors; guests from the assembler. Expected addresses are counted by hand, tables are computed by the test from the distances it wants.

| Test | Checks |
|---|---|
| `tool_analyse` | the family's first guest function by function, coverage and used bytes against a list; a program of 2000 functions; calls kept in r13, `bsrf`, far jumps and other views; literals that are written, also in a stub before it is copied; two programs at one address; calls that do not come back; every kind of problem |
| `tool_analyse_tables` | one case for each shape of a table, with who makes it; a table that ends at its first target; two switches with one jump; jumps that stay open; the configuration's tables |
| `tool_analyse_seeds` | functions reached only by addresses; texts and tables that decode and must not become functions; handlers of both processors; position-independent code; landings; a guess whose callee is none |
| `tool_analyse_labels` | tails that two functions share, on both sides of a third; what stops a processor; loops that wait and loops that do not; store queues and cache as memory; 120 programs of random bytes, whose results have to hold together |
| `tool_analyse_report` | the written analysis read back as a configuration gives the same result |

Every result in these tests goes through `broken()` (`analyse_support.hpp`): blocks inside the section, no block that goes on nowhere, every label found by the run time's rule, every byte counted once.

## Origin

Ported and adapted, texts in [../licenses](../licenses): the recognisers of jump tables, the acceptance of pointers, the search for frames, constant propagation over a function and the marking of slots from
[callumjenkins/saturn-recomp](https://github.com/callumjenkins/saturn-recomp) `a7dfd0329533ad20d6918a51d0ea52b1cca812e5`, `src/saturnrecomp/recomp/discover.py`, and
[vs-sr-dev/saturnkit](https://github.com/vs-sr-dev/saturnkit) `3e03fb9f838b229d959f9f15f31b49fafbce4c04`, `recomp/discover.py` (both MIT, (c) Samuele Voltan, Callum Jenkins): `walk.cpp`, `constants.cpp`, `tables*.cpp`,
`seeds_guess.cpp`. From Python to C++, and from sequences of instructions to values. The two phases, finding first and writing bodies when all beginnings are known, after
[DCRecomp/BlueStingerRecomp](https://github.com/DCRecomp/BlueStingerRecomp) `13b7b8f63880fad1c19e9e70a9b12872ee425239`, `translator/analysis/analysis.cpp` (MIT): `seeds.cpp`. Read for design only, nothing taken:
[CodaLilitari/katana-recomp](https://github.com/CodaLilitari/katana-recomp) `ded8f8b9b6e783b43e2337fc9ee16ad482dafffe` (idle loops, literals that are written).
