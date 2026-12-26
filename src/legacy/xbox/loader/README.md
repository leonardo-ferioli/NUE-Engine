# legacy_xbox_loader: executables of the Xbox

Reads an XBE, prepares it for the recompiler, and puts it in the memory of the running console. Option `NUE_WITH_LEGACY_XBOX_LOADER`, target
`nue::legacy_xbox_loader`, tool `nue_xbox_unpack <default.xbe> <folder> [name]`.

| File | |
|---|---|
| `parse.cpp` | header, certificate, sections, SDK libraries, import table; the four pairs of constants that hide the entry point; `to_program` |
| `image.cpp` | the image in memory as the kernel puts it: headers, preloaded sections, import table; `load_section` and `unload_section` with their counts |
| `tools/unpack.cpp` | the tool |
| `tools/gen_exports.py` | writes `kernel_exports.inc` from nxdk's list of the kernel's exports |

## Coverage

Implemented: retail, debug, beta and Chihiro executables; sections on demand. Accepted and ignored: the signature, the digests of sections, the logo, the debugger's
import table. Missing: disc images (XDVDFS).

## Differences from the console

Signatures are not checked. A section keeps its bytes after it was unloaded.

## Tests

`xbe`: executables written by the test (`tests/legacy/xbox/xbe_builder.hpp`), read, unpacked and loaded; damaged ones.
