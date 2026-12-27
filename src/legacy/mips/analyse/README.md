# The analysis of nue_mips_recomp, and the ELF reader

`analyse()` ([analysis.hpp](analysis.hpp)) looks at a `Program` before any C++ is written: where functions begin and end, where control enters them, which jumps go through a table. `write_analysis()` gives the
result back as the two lists that a configuration takes. The ELF reader ([elf.hpp](../../../../include/nue_legacy/mips/elf.hpp), `../runtime/elf.cpp`) is part of the run-time library: the loaders of the
PlayStation 2 and the PSP use it, and so do ELF files of decompilation projects.

| File | What |
|---|---|
| `image.*` | the instructions of each code section, decoded once; relocations by place; imports; what the configuration calls data |
| `state.*` | what the registers hold along a path: constants, indices, addresses made of both, words loaded from a table, and which comparisons hold there |
| `extent.*` | one function: every path from its first instruction, and where the function stops |
| `tables.cpp` | the table behind a `jr` |
| `seeds.cpp` | the functions that are certain, and what follows from them |
| `pointers.cpp` | addresses that somebody mentions, and what makes them believable |
| `gaps.cpp` | what is left, and the result |
| `report.cpp` | `write_analysis` |

## How functions are found

In this order; after each function that is found, what it calls is followed first.

1. The configuration, function symbols, the entry point, the targets of `jal`, `bal` and `jalr` to a constant, `jal` relocations, and whatever another function jumps or branches to. These are certain: they end
   the function before them. A body with two entries becomes two functions, and the first runs on into the second.
2. Addresses in relocations (`lui`/`addiu` pairs, words) and names without a type.
3. Addresses that reached code makes with `lui` and `addiu` or `ori`.
4. Words in data, and in what is left of the code sections.
5. Code between the functions that nobody mentions.

From 2 on it is a guess, and a guess has to hold together: no invalid word, no way out of the section, an end. From 3 on it also has to begin where a function can (after the end of another one, after padding, after
a table, or with a frame), and nothing may load data from it. From 4 on its calls must have kept `ra` first and go to places that can be functions; the last kind may not use a register that a caller does not set.
None returns with a stack pointer that it did not get. A guess never cuts another function; it becomes a part of one that jumps into it: the words of a jump table look like functions until the function with the switch
is found. What a guess calls is certain, what it jumps to is a guess as well. When nothing more is found, the guesses that are left become certain, and the search goes on with what follows from that.

A function ends after the last instruction that is reached. `j` and `b` ahead of everything that was reached stay in the function when its frame is still there or the code at the target comes back, and leave it
when the frame was given back or a frame is made there. After a call, a syscall or a break the function goes on, unless what follows is padding, data, the beginning of a function with a frame, or code that returns
while the frame of this function is still there: then the call was one that does not come back.

## Coverage

| | |
|---|---|
| Implemented | r3000a, iop, vr4300, r5900, allegrex: branches (likely, linking, coprocessor 1 and 2), `eret`; overlays (sections that share addresses are kept apart; a relocation says which one is meant); `not_code`; imports, also in the place of a function of the program; sizes and tables from the configuration |
| Jump tables | absolute entries, and entries that count from a constant such as gp; the base folded into the load, made before, with `ori`, from gp, or in a saved register; `sll` before, in or after the slot; numbers that do not begin at 0, with the difference in the index or in the table's address; limits by `sltiu`, `slti`, `sltu` with a register, a mask, `ext`; indices kept on the stack; 64-bit extensions; `abs32` relocations; two tables in a row |
| Reported, with the address | a word that is no instruction and that a function comes to; a branch in a delay slot; a branch to an address outside the program; a function that runs off its section; a branch without a slot; control that goes into `not_code`; an entry point or a function of the configuration that is not in the code; a table of the configuration that leaves its function |
| Not a problem | data that decodes badly, or well, when nothing leads to it; a jump or call to an address outside the program (it goes through the table of functions at run time); a `jr` that nothing explains: `leaves_by_pointer`, and a comment in `write_analysis` |

What it cannot know, and what the configuration is for:

- A function without a frame that follows a call which does not return, and that itself does not return or keeps the frame out of sight, becomes the end of the caller. Its address, wherever it turns up, or its name
  (`functions`) separates them.
- An array of functions without frames, read by a checked index right beside them, looks like a switch. They run correctly as parts of the function that jumps to them; if somebody else has the address of one, only
  code made with `checked_returns` finds it. Naming one ends that.
- A function that is reached only through a computed address and whose code does not look like a compiler's is not found. The run stops there with its address (`Host::missing`).
- Overlays: a configuration knows places by their address only. A function named at an address that several sections have is looked for in each of them, and a name goes to the one of its size; jump tables of such
  sections are written as comments, because the analysis finds them again and the list could not say whose they are.
- The MIPS16 and microMIPS encodings do not exist on these consoles and are not looked for. The vector units' and the signal processor's programs have tools of their own.

## The ELF reader

ELF32, machine 8, both byte orders. Every table and every offset is checked against the file, also the contents of loaded sections, tables and segments; debug sections that were cut off are let through and
`bytes()` answers null for them. `program_from_elf`: the allocated sections, or the `PT_LOAD` segments when there are none; symbols; `gp` from `_gp`, else from `.reginfo`; relocation types 2, 4, 5 and 6 of `SHT_REL`
and `SHT_RELA`, whose targets are read from the linked words. `.vutext`, `.vudata` and `.DVP.overlay*` are not code: they are programs of the vector units. Object files are refused. A console's own types (IRX, PRX) are
its loader's business.

## Tests

No binary: everything is assembled by the tests, and what they expect is what the assembler was told (where a function was begun, where a label was bound).

| Test | What it checks |
|---|---|
| `nue_test_legacy_mips_elf` | files of both byte orders, with the section headers at either end: tables, symbols, relocations worked out by hand; no section table; more sections than fit in the header; cut at every length (always refused, with a message); every byte damaged |
| `nue_test_legacy_mips_analyse` | 600 programs made at random and one written by hand: the same program with names, without them, and with its data apart gives the same functions, labels and tables, on all five processors, and what comes out is what was written; 25 forms of a switch; overlays; names without a type; every kind of problem; `write_analysis` read back with `read_config` |

## Origin

[N64Recomp/N64Recomp](https://github.com/N64Recomp/N64Recomp) `598ce2080004a5672d604dceadbda436045307b7`, MIT, (c) 2024 Wiseguy, `src/analysis.cpp` and the relocations of `src/elf.cpp`: following each register from `lui` to
`jr` (`state.*`), the end of a table without a known size (`tables.cpp`), high halves that share a low one (`../runtime/elf.cpp`). Written again on another structure; licence in
[../licenses/N64Recomp__N64Recomp.txt](../licenses/N64Recomp__N64Recomp.txt). The rules for addresses in data are those of NUE's own Xbox 360 recompiler (`src/legacy/x360`). Forms of switches of the PlayStation 2 and the
PSP: research notes on PS2Recomp (GPL-3.0), read for behaviour only.
