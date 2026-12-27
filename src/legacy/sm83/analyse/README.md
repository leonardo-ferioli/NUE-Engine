# Which bytes of a Game Boy ROM are code

Part of `nue_sm83_recomp`. In: the configuration with the ROM (`config/config.hpp`). Out: `Analysis` ([analysis.hpp](analysis.hpp), the contract with the emitter): every instruction by window, bank and address with how it was
found, the places where control arrives, the tables, and the places where nobody can know where it goes.

A cartridge has no sections and no list of routines, the same address is other code in every bank, and what does not decode is only 11 opcodes of 256. So the analysis follows the program from where it begins, with what
registers and memory hold on the way, and works out where the jumps go that do not say it.

```
 analysis.cpp   0100, the interrupts, the configuration ->  walk  ->  tables, one entry at a time ->  symbols  ->  what comes out
                                                             | ^          pointers in memory
                                                             v |
   walk, walk_control   lines of instructions; at each jump: which bank, which address, what a routine does with them
      constants(_step)  the values of registers, 16 cells of memory, the stack, the mapper; how they are joined where ways meet
      routine(_apply)   one routine run with unknowns, and its result in the words of a caller
      rom_view          the mappers
   graph                who leads to whom, and how certain that is: takes back what a wrong guess led to
   memory               code that is copied to memory: what it calls in the ROM
   report               write_analysis
```

## How a jump is resolved

There is no list of shapes of code. A value is `number`, or `base + offset + scale * index`, or a byte read at such an address, and what counts is the value that the jump goes to ([constants.hpp](constants.hpp)):

| HL, or the address on the stack, is | then |
|---|---|
| a number | it goes there. At 4000 the bank is what the mapper was given last, on this way through the program; up to 8 banks when ways with different ones have met |
| two bytes read at `number + scale * index` | a table: `ADD A,A`, `ADD HL,DE`, sums byte by byte with `ADC` or with `JR NC` over `INC H`, entries of any size, halves in two tables, a bank in the entry |
| two bytes read from a cell of memory | what any instruction of the program stores there, also byte by byte or through a routine; also the operand of a `JP` that is written into memory |
| `number + scale * index`, where the program loads that number | a row of `JP n16`; its neighbours are followed as well |
| something of the caller | the question goes to every place that calls the routine, or jumps to it |

**Routines** ([routine.hpp](routine.hpp)) are run once with unknowns in the registers, both ways at conditions, through the calls inside of them, up to 600 instructions. What comes out covers bank setters, calls into other banks
through a routine of bank 0 with bank and address in registers, behind the `CALL` or in a table, arguments behind a `CALL` (a fixed number, or up to a byte with a certain value), tables behind an `RST`, routines that drop their
return address or never come back, and what registers and memory hold afterwards. A bank that comes out of memory at the end of a routine is the old one, put back.

**Tables** end nowhere in the ROM. An entry is taken when its bytes are not known for something else, no instruction loads the address where it is, it points into the ROM, not into the header and not into the table, and what it
points to decodes. What it leads to is followed before the next one is read, so the code behind a table is known when the reader comes there.

**How certain a place is** decides what happens when something leads to a missing opcode. A guess (a table, an address in memory, a bank, a symbol) goes with everything that only it reached. Behind a call the line is
taken back to the call, but not over a condition: that would be real code with data on a way that is never taken. What the configuration names, and what follows from it and from 0100 for sure, stays; the place is reported.

## What is known and what is not

| | |
|---|---|
| Mappers | none, MBC1 with both registers and its second mode (another bank at 0000), with several games in one cartridge, MBC2, MBC3, MBC30, MBC5 with nine bits; HuC1, HuC3, MBC7 and the camera as one register at 2000-3FFF. A header without a mapper and more than 32 KiB is taken for an MBC5 |
| | MMM01, MBC6, TAMA5: which bank is shown is not known after a write. Calls into it are open, the rest is found |
| Banks | known through calls and jumps, after a routine that sets one, after `CP n` with the bank in A, for each of several callers; a change of the bank under the code itself, by the code or by a routine; rows of `JP` at the start of several banks, called with a bank that nobody knows: all of them |
| Interrupts | the five places, unless there is filling or no code. With `HALT`, interrupts off and one waiting, the instruction inside of the next one (the byte that is read twice) |
| Stack | an address that is pushed and returned to; one that is pushed before a jump, as the place where the target returns; `INC SP` twice; `LD SP` makes everything below unknown |
| Configuration | entries, traces, data, tables, arguments, code in memory. Hooks are the emitter's |
| Symbols | taken for code when they decode and nothing else is known about the place, last of all |

**Not recognised**, and left to the run loop, which the report shows with the entry that would settle it:

- a table whose number of entries is needed because data follows that looks like entries: it is read too far (more code, never wrong code);
- a table read by a loop or a search (`CP (HL)`, then the address behind the match); a table of tables; an address that is computed otherwise than by sums and doublings (`SWAP`, `OR`, a multiplication);
- a computed place in a row of `JR`, or in a page without the program naming its start (`LD H,40; LD L,A; JP HL`);
- a bank that comes out of memory which the way before did not write (the bank of a map, of a saved state);
- arguments behind a call whose number is counted in a loop or comes out of memory: the line ends at the `CALL`;
- code that is written or copied to memory, unless `[[ram_code]]` or a trace gives it;
- a condition that is always true (`XOR A,A; JR Z`): both ways are followed, and data behind it that decodes counts as code;
- a routine with so many ways that 600 instructions do not go through them: registers behind the call are unknown then, and it is taken for one that returns.

## Problems

An entry, a trace or an entry of a `[[jump_table]]` that is no instruction, is in `[[data]]` or outside of the ROM; `[[data]]` or a table outside of the ROM; a `[[ram_code]]` that begins with no instruction; fewer than 16
instructions from 0100. Everything else that nobody knows is no problem but an open place (`Analysis::unresolved`).

`write_analysis` writes what a plain walk would not find again, as `[[entry]]` and `[[jump_table]]`. Read back as a configuration it gives the same code. Tables with a bank in the entry, or with halves apart, have no words there:
their targets are entries.

## Tests

`tests/legacy/sm83`, cartridges as text. What should be found is counted by hand from the text, as a set of instructions: what is missing fails, and so does what is too much.

| Test | Checks |
|---|---|
| `tool_analyse_guests` | the nineteen guests of `guests.hpp`, exactly, without a word in the configuration: tables, open places, how each was found |
| `tool_analyse_banks` | the registers of the mappers against numbers from Pan Docs; bank 20 at 0000; the bank set in another routine and used by several; `CP`; rows in several banks; a bank that changes under the code; nine bits |
| `tool_analyse_routines` | calls into banks in the two forms of GBDK, one of two callers unknown, records of address and bank, texts behind a call, routines that never come back with data behind the call that decodes, pushed addresses |
| `tool_analyse_tables` | fifteen ways to choose an entry, tables in a bank and for one, nine ends of a table, rows of `JP`, a pointer that only looks like a table |
| `tool_analyse_guesses` | addresses in memory, a `JP` in memory, what goes and what stays at a missing opcode, interrupts, entries, symbols, data, tables and code in memory of the configuration with their problems; the graph by itself |
| `tool_analyse_values` | 498 instructions with numbers in the registers against the interpreter; sums with an index; joining; a summary in the words of a caller |
| `tool_analyse_large` | a program made by chance, 1,500 routines in 24 banks with calls in five forms, tables and data between them: every one of its some 22,000 instructions and no other; 60 ROMs of noise, whose results have to hold together |
| `tool_analyse_report` | the written analysis, read by `read_config` and analysed again, gives the same code |

The guests are translated with this analysis for `nue_test_legacy_sm83_guests`, `_single` and `_random` as well.

**Not measured:** how much of a commercial game is found. That needs a game and a trace of it; nothing here was tuned on one.

## Origin

| From | What | Where |
|---|---|---|
| [vs-sr-dev/gbkit](https://github.com/vs-sr-dev/gbkit) `1bdfdc9360686213c518d33cb2e21ee1269875e3`, MIT, (c) 2026 Samuele Voltan | `recomp/farcalls.py`: running a routine with its inputs as symbols, ported from Python and widened; `recomp/tables.py`: what a plausible entry is, the end of a table behind its call | `routine.*`, `tables.*`, `Walk::plausible` |
| [Xalcker/retrorecomp](https://github.com/Xalcker/retrorecomp) `83259f0e4c48f6c3b40ec7dbd3b399188dcbc37f`, MIT, (c) 2026 Xalcker | rules of `gb/src/gbrecomp/gbrecomp.c`, written anew: entries read after what they lead to was followed, a loaded constant ends a table, rows of `JP`, addresses in memory, a pushed address before a jump, the bank that is compared with A | `tables.*`, `pointers.*`, `walk_control.cpp` |
| [arcanite24/gb-recompiled](https://github.com/arcanite24/gb-recompiled) `9150f87d82fa98abcb6ea22329170463f9702eb8`, MIT | read for comparison (`recompiler/src/analyzer.cpp`): the state of the mapper joined where ways meet. Nothing taken | |

Texts of the licences: [licenses](licenses). The registers of the mappers are from Pan Docs (CC0). The two banked calls in the tests have the form that GBDK's documentation describes; the text is NUE's.
