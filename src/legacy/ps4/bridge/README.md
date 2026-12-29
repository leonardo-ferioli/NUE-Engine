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

## A title, from its files to its end

`load_module` puts a file in the window: at any address, or at the one place where a program that was linked for it works. It takes the recompiled functions only if the places where
the module is entered (entry point, `DT_INIT`, `DT_FINI`, else an export) are among them: the table of another version of the file is refused and named. `link_modules` numbers the
thread-local storage, the program's first, binds the imports and protects the pages. `start_title` makes the main thread. On its stack is what the console's kernel leaves there
(argc, argv, environment, auxiliary values); on it the modules that the program needs start, the C library first and each behind those it needs, and then the program.

| An import is | |
|---|---|
| replaced by the host program (`override_import`) | that, also when a module of the title has it |
| exported by a module of the title | the module it names; if that one does not have it, any other that exports the name in the same library. A weak name only if there is no other |
| in a table of the layer | the host function, or a stub for `NUE_PS4_MISSING` |
| nobody's | weak: 0. A function: a stub that stops the title when it is called, with library, name and caller. Data: 256 zeros |

A module nobody needs is linked and waits. `start_module` starts it, once, after those it needs; other threads that ask meanwhile wait for the same answer. `unload_module` ends it and
leaves its memory; started again it has its data and its thread-local storage as linked.

| The title ends | exit handlers and `DT_FINI` | the handler of `set_exit_handler` | then |
|---|---|---|---|
| `exit_title` (`_exit`, `sceKernelTerminate...`) | not run: `exit` of the C library has done it | told, on the thread that called | the process ends, unless the handler left with `exit_thread`: then `wait_title` answers |
| the entry of the program returns | run | told | `wait_title` answers |
| its last thread ends | run, on that thread | told | `wait_title` answers, with 0 |

## Coverage

| | State |
|---|---|
| Calling convention: integers, floats, `...`, `va_list`, structures in registers and on the stack, results | done |
| Libraries: by NID, overrides, data, a stub with the name for what is missing | done |
| Window of memory: ranges, pages, physical memory at several addresses, `hold_memory` | done; what each host can do: [memory/README.md](memory/README.md) |
| Threads, thread-local storage, `exit_thread`, the end with the last thread | done |
| Modules: loaded, linked, started, stopped, unloaded; lookups by handle, address, name; exports; `.eh_frame` for the title's unwinder, in the three ways files name it | done |
| Process parameters: names, priority, stack, flexible memory | read. The rest (C library, memory pages, file system) is there for whoever asks: `Module::process_param` |
| The title's entry, its end, exit handlers | done |
| Preinit functions (`DT_PREINIT_ARRAY`) | not run, only read (`ModuleFile`) |
| A module that nobody loaded, asked for while the title runs | cannot be: it has no recompiled code. The log names it |

## Differences from the console

- Execution protection is kept in the books only: no code of the image is ever run.
- `long double` arguments are not passed to host functions.
- Every import is bound when the modules are linked; the console binds functions when they are first called. A module can be unloaded and its addresses stay good.
- The program headers are not in memory, on the console either; the base of the run-time linker, which the console tells in the auxiliary values, is 0.
- The console gives priorities from 256 to 767; the host has four steps for them (`host_priority`).
- Modules start one after the other on the main thread. The rest of what the console does before (its own libraries' start) is `add_library` and nothing more.
- The entry of a program returning is an end; on the console it is a crash, and no program does it.

## Tests

| Test | What it checks |
|---|---|
| `abi` | the convention, names against 16 published hashes, libraries; a program at the address it was linked for, whose entry returns |
| `threads` | the window, threads, storage in two steps and too large for the room of a running thread; a title that ends with its last thread |
| `memory` | see [memory/README.md](memory/README.md) |
| `process` | a title of six modules written by the test, with hand-made recompiled functions: imports from modules and from the layer, one name in two modules, modules that need each other, thread-local variables of two images, a thread, a missing function, a module started by name, unloaded, refused and started again, its end; files, tables and addresses that are refused; `.eh_frame` in its three forms; four threads that start one module |
