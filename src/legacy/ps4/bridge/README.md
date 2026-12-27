# ps4/bridge: between recompiled code and NUE

A guest pointer is a host pointer; a guest function is `void f(X64Context&)`. The bridge says what an address is, passes arguments both ways as the console's convention does, binds a
title's imports, and gives it memory, threads and a way to start and end.

| Folder | Header `nue_legacy/ps4/bridge/` | |
|---|---|---|
| `imports/` | `abi.hpp`, `library.hpp`, `nid.hpp` | host functions from their C++ signatures; the console's libraries as tables; names to hashes, by the compiler |
| `memory/` | `memory.hpp` | the window of address space, below 1 TiB, that everything of a title lives in |
| `threads/` | `thread.hpp` | a guest thread: registers, stack, control block (`fs`), thread-local storage |
| `process/` | `process.hpp` | images loaded, linked, started; the end of the title |
| `services/` | `services.hpp`, `sound_decoder.hpp`, `errors.hpp`, `host_program.hpp` | what the modules of the console ask of each other; error numbers; what the host program gives the generated code |

Rules for a host function that calls the guest: always `call_guest`; read the arguments before; keep locks in objects that release themselves, because an exception of the title and
the end of a thread pass through as C++ exceptions.

## Coverage

| | State |
|---|---|
| Calling convention: integers, floats, `...`, `va_list`, structures in registers and on the stack, results | written, tested |
| Libraries: by NID, overrides, data, a stub with the name for what is missing | written, tested |
| Window of memory: ranges, pages, `hold_memory` | written, tested. One view of physical memory only (no aliases), and the console's own addresses only where the host has them free in one piece |
| Threads, thread-local storage, `exit_thread` | written, tested |
| Loading, linking and starting a title | declared only |

## Differences from the console

- Execution protection is kept in the books only: no code of the image is ever run.
- `long double` arguments are not passed to host functions.

## Tests

`abi` (convention, names against 16 published hashes, libraries), `threads` (window, threads).
