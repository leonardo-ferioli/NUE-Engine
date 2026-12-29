# ps4/loader: executables of PlayStation 4

Reads an `eboot.bin` or a `.prx` (ELF64 with the console's own types and tables, alone or inside a SELF whose segments are plain), checks it, copies its segments and applies its
relocations. Reads `param.sfo`. Knows no thread, no library and no recompiled code: it needs `nue::nue` only, so a tool can use it.

| Header `nue_legacy/ps4/loader/` | |
|---|---|
| `elf.hpp` | the structures and numbers of the format |
| `module_file.hpp` | `parse_module`, `copy_image`, `file_position`: what is in the file |
| `linker.hpp` | `relocate`: the caller says who a symbol is |
| `param_sfo.hpp` | the title's id, version and numbers |

| Source | |
|---|---|
| `bytes.hpp` | the bytes of a file with every offset checked; messages: "eboot.bin: what is wrong" |
| `container.*` | the headers of the ELF, and where its bytes are when it is in the pieces of a SELF |
| `segments.cpp` | the program headers: what is loaded and where, thread-local storage, process and module parameters, unwind data, entry point |
| `dynamic.cpp` | the dynamic table: where strings, symbols and relocations are, names of files, modules and libraries, start and stop functions, fingerprint |
| `symbols.cpp` | symbols with the names of their library and module, relocations |
| `module_file.cpp`, `linker.cpp`, `param_sfo.cpp` | the functions of the headers |

`parse_module` checks everything that the others trust. After it, segments do not overlap and the file has all of them; every string ends inside its table; every relocation names a
symbol that exists; the entry point, the start and stop functions, the tables of constructors, the template of the thread-local storage, the parameters and the unwind data are inside
the image. `relocate` checks the place and the target of each relocation by itself.

## Coverage

| | State |
|---|---|
| `param.sfo` | written, tested, also with 3,000 damaged files |
| ELF of the types `0xFE00`, `0xFE01`, `0xFE10`, `0xFE18`; SELF with plain segments | written, tested with files that the test makes; no file of a real title has been read |
| Segments, dynamic table, symbols, names by library and module, parameters | written, tested field by field |
| Relocations `NONE`, `64`, `PC32`, `GLOB_DAT`, `JUMP_SLOT`, `RELATIVE`, `DTPMOD64`, `DTPOFF64`, `DTPOFF32`, `TPOFF64`, `TPOFF32` | written, each tested against its formula |
| Relocation `COPY`, and any other kind | refused, by name: the console's linker has none either |
| Hash table, flags, start of the import slots, original file name, tags that nobody knows, sections, notes, comment and version segments | passed over. The hash table counts the symbols when nothing else does |
| Encrypted or compressed segments, packages (`.pkg`) | refused, by design: NUE has no keys. The message asks for the decrypted file |

## Differences from the console

- Every import is bound when the title is loaded; the console binds functions when they are first called. A function that nobody has is a stub of the resolver's, not a refusal.
- The console wants a segment to start at a whole page of the file, and the segments to follow each other without a gap. Here neither matters.
- Signatures and digests of a SELF are not looked at.

What is as on the console and may surprise: `DTPMOD64`, `DTPOFF64` and `DTPOFF32` add to the word that is in the place, so `relocate` is for once; an image may have code at address 0,
which is why `has_init` and `has_fini` say whether there is such a function; the numbers of imported and exported libraries are one row.

## Tests

| `nue_test_legacy_ps4_loader_` | |
|---|---|
| `module_file` | a program and a shared object written, read and compared field by field, plain and in a SELF, at 0 and at another address; the copy byte by byte; some 70 files with one thing wrong and what the message has to say; the distances and the unwind data that the writer makes |
| `linker` | every kind of relocation; imports asked for once; weak symbols; a fixed program; a program bound to a shared object; what has to be refused |
| `damaged` | small files whose end is the end of the readable memory: cut at every length, every byte changed in six ways, 36,000 random changes; what can still be read is placed and relocated between pages that cannot be touched |
| `param_sfo` | |

`tests/legacy/ps4/support/image_writer.hpp` writes the files: functions, constants, variables, imports, exports, relocations, thread-local storage, parameters and unwind data with
tables for C++ exceptions, as a program, a fixed program or a shared object, plain or in a SELF. The tests of the other parts make their titles with it; its example is at its head.
It shares nothing with the reader.
