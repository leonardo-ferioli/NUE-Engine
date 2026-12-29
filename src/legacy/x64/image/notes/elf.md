# ELF images: PlayStation 4 titles and their modules

Read by `image/elf.cpp` (headers, dynamic table, symbols, relocations) and `image/eh_frame.cpp` (functions and landing pads), with the numbers of `image/dwarf.h`. The result is the `Image` of
`image.h`, mapped for the address the file was linked for: nothing is relocated, no import is bound. The structures and numbers of the format are those of `nue_legacy/ps4/loader/elf.hpp`; no code of
the loader is used, and the two agree on what they accept.

| Read | What becomes of it |
|---|---|
| Container | an ELF, or a SELF whose pieces are neither encrypted nor compressed |
| Headers | x86-64, FreeBSD, one of the console's types. `preferred_base` is the lowest address of a loaded segment; `relocatable` is false for the types that work at one address only (`0xFE00`, `0xFE01`); the entry point of a program, and of a module that has one |
| Segments | `PT_LOAD` and `PT_SCE_RELRO`, in pages of 16 KiB. Relro is read-only whatever its flags say: once it is relocated nobody writes there |
| Thread-local storage | where the template is; `tls_template` |
| Dynamic table | libraries and modules by number; `DT_INIT`, `DT_FINI` and the three arrays go to `initializers`, in the order in which they run. 0 and -1 in an array stand for nothing |
| Undefined symbols | an import for each `GLOB_DAT`, `JUMP_SLOT` and `64` relocation against one: the slot, the library, the module, and the 11 characters of the name |
| Defined symbols | exports, with the same 11 characters, or the whole name when it is not encoded. A thread-local variable or a number has no address |
| `RELATIVE`, and the others against a defined symbol | a `PointerSlot` with the address inside the image |
| `.eh_frame` | the extent of every function; `handler_data` is the address of its table of landing pads |
| `.gcc_except_table` | the landing pads, as `resume_points` |

## Names

An import has a hash in place of its name, and the analysis asks for names: what never comes back (`abort`, `__cxa_throw`, ...) and what comes back twice (`setjmp`). `kKnown` in `elf.cpp` lists those; an import
whose hash is that of one of them gets the real name. A name that a configuration adds in `no_return_names` or `setjmp_names` has to be the 11 characters, unless it is in that list.

## Where .eh_frame is

`PT_GNU_EH_FRAME` should name a header, `01 1B 03 3B`, that says where `.eh_frame` is and has a table of its entries. In the console's files it can also

- begin some bytes before the header. The relative numbers in the header then count from the place that the program header names;
- cover the table only, with `.eh_frame` right before it.

The header is tried at the place that is named, then at every place behind it that has these four bytes, with numbers that count from the first place and then from its own. It counts when it leads to an entry
that makes sense. When none does, the read-only segments are searched for the form of `.eh_frame`: a shared entry, entries of functions that all begin and end in one piece of code, an entry of length 0. The
same search is made without any program header; there, finding nothing is no error.

An end in the middle of `.eh_frame` does not end it: whatever the table of the header names and was not read is read too. Without an end the table says how many entries there are.

Of several entries with one start the longest counts that ends before the next function: linkers leave entries of functions that they dropped or found to be the same. An entry without an address or a length
says nothing.

## Accepted and ignored

Signatures and other pieces of a SELF; section headers; the fingerprint, names of files, versions and attributes; process and module parameters; the instructions for the unwinder and the routine that reads the
landing pads. Relocations for thread-local storage and distances (`PC32`) are checked and give nothing.

## Refused, with the reason and the place

What the console's loader (`src/legacy/ps4/loader`) refuses: files for another processor, system or console, stub libraries, tables of an ordinary ELF, everything that points outside the file or the image, copy
relocations, unknown ones, imports of libraries that the file does not name. An encrypted or compressed SELF is refused with its path. Besides:

- two relocations that share some of their bytes. In one place the last one counts;
- an image of more than 2 GB, further than code reaches its data;
- entries of `.eh_frame` about something that is not code or runs out of it, shared entries of an unknown form, landing pads outside of functions.

## What it cannot know

- An export at an address outside the image is listed without one, and nothing says so.
- Whether a `PC32` relocation reaches into another image: the code that has it would need the address, and the recompiled code does not get it. The loader does it; no compiler of the console is known to make it.
- Functions that `.eh_frame` does not have, code written by hand above all. The analysis finds them by calls and pointers.
- The search takes the first thing that reads as `.eh_frame`; whether a header should have been there, it does not say.

## Tests

`nue_test_legacy_x64_image_elf` (`tests/legacy/x64/tool_tests/test_image_elf.cpp`), on every host that has the tool.

- Titles made with the image writer of the console's tests (`tests/legacy/ps4/support/image_writer.hpp`): a program at 0 and at 4 MB, a module, a program for one address; each with the three kinds of header for the
  unwind data, plain and inside a SELF. Everything that is read is compared. The analysis takes them: landing pads and the way back from `setjmp` are ways into their functions, and nothing is behind a call of `abort`.
  `recompile()`, the whole tool, gives code without a problem.
- Unwind data written byte by byte: 15 forms of addresses, with and without a header; lengths of 64 bits; tables whose landing pads count from another function; ends in the middle, no end, dropped functions.
- 51 files and 13 pieces of unwind data with one mistake each, whose error has to name it; an encrypted and a compressed SELF.
- Damaged files, plain and inside a SELF: cut short, every byte changed in three ways, and 24000 with several random numbers. Each has to give an error or an image that does not contradict itself.
- On Linux, the unwind data of the libraries of the test's own process (the C and C++ libraries among them), with their header and without it, against what the C++ runtime's `_Unwind_Find_FDE` answers for the first and last byte of
  every function and for every 32nd byte of the code; and the place where a `catch` of the test went on, behind a landing pad.

No title and no module of the console was read: the three kinds of header are written from what others found (below). Nothing watches memory in CI; that nothing is read outside the file or the image rests on the checks of `get`,
`Image::read` and `DwarfReader`.

What an ordinary linker writes was looked up before, with a model in Python: 14 libraries of the Android NDK and one program that has not been converted for the console. All 15 have a whole header, `zR` and
`zPLR` entries with relative addresses of 4 or 8 bytes, no two functions that overlap, and every landing pad inside its own function. That was the model and not this code, and it is not part of CI.

Sources: `.eh_frame`, its header and the forms of addresses are those of the Linux Standard Base and DWARF 4, the tables of landing pads those of the Itanium C++ ABI. The console's numbers are in
`nue_legacy/ps4/loader/elf.hpp`; `docs/THIRD_PARTY_PS4.md` says where they come from. PS4Recomp and shadPS4 (both GPL-2.0-or-later) were read for what the console's files do with `PT_GNU_EH_FRAME`:
facts, no code.
