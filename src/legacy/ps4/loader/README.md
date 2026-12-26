# ps4/loader: executables of PlayStation 4

Reads an `eboot.bin` or a `.prx` (ELF64 with the console's own types and tables, alone or inside a SELF whose segments are plain), checks it, copies its segments and applies its
relocations. Reads `param.sfo`. Knows no thread, no library and no recompiled code: it needs `nue::nue` only, so a tool can use it.

| Header `nue_legacy/ps4/loader/` | |
|---|---|
| `elf.hpp` | the structures and numbers of the format |
| `module_file.hpp` | `parse_module`, `copy_image`: what is in the file |
| `linker.hpp` | `relocate`: the caller says who a symbol is |
| `param_sfo.hpp` | the title's id, version and numbers |

## Coverage

| | State |
|---|---|
| `param.sfo` | written, tested, also with 3,000 damaged files |
| `parse_module`, `copy_image`, `relocate`, SELF | declared; they refuse every file until they are written |
| Encrypted or compressed segments | refused, by design: NUE has no keys |

## Tests

`param_sfo`.
