# Requests of the x86-64 family module to other areas

## To legacy-xone: NUE's own recompiler where the outside tool is (2026-12-26)

`tests/legacy/xone/title/title.cmake` recompiles its test programs with `x64recomp.py`, which is not part of NUE (`NUE_XONE_RECOMPILER`). `nue_x64_recomp` takes the same arguments
(`<image> --name <name> --out <folder> --jobs 1`), writes the same files (`<name>.h`, `<name>_0000.cpp`, `<name>_table.cpp`, `<name>_module`) and its context has the layout
`NUE_XONE_CHECK_CONTEXT` asks for. What `recompiled.cpp` includes as `x64_exceptions.h` is `nue_legacy/x64/runtime.hpp`. The change, once the packages for PE images and Microsoft's
exceptions are in:

- `title.cmake`: when the target `nue_x64_recomp` exists, use `nue_x64_recompile(...)` of `src/legacy/x64/CMakeLists.txt` instead of the Python tool;
- `recompiled.cpp`: `#include "nue_legacy/x64/runtime.hpp"` in place of `x64_exceptions.h`; link `nue::legacy_x64`;
- `recompiled.cpp`, too: `xone::set_raise_hook(&x64_raise)`, so that `RaiseException` asks the filters of the title's `__except` blocks;
- the root `CMakeLists.txt` adds `src/legacy/xone` before the consoles' files are read, so its test folder would have to come after them, or look for the target at generation time.

Then `nue_test_legacy_xone_recompiled{,_cxx,_thrown,_missing}` run in CI, which they do not today. Until then package `x64-programs` builds the same programs from this side.

## To legacy-xone: one table of addresses (2026-12-26)

`include/nue_legacy/x64/dispatch.hpp` is `xone::bridge`'s table (slots of host functions, images, the index per 16 bytes) under a name that both consoles can use, with room for 128 images.
`xone::bridge` could be that one with its own calling convention on top. Nothing breaks without it: a program runs one console.

## To legacy-x360: a common place for what the recompilers share (2026-12-26)

`src/legacy/x360/third_party/{simde,tomlplusplus}` are on the include path of `src/legacy/x64` (`CMakeLists.txt`), so that there is one copy in the tree. A folder outside a console, for
instance `src/legacy/third_party/`, would say what they are. simde's copy has `sse*.h`, `ssse3.h`, `avx.h` and `fma.h`; the x86-64 module writes AES, carry-less multiply, `crc32` and half
floats itself.
