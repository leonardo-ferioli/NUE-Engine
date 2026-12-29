# ps4/system: libkernel and the system libraries

The functions a title imports from the console's own modules, over NUE. One folder per subject; `module.hpp` lists them and says which library each answers for. `time/exports.cpp` shows the
shape: functions with their real names and the console's types, a table, `add_<folder>()`.

## Folders

libkernel, and libScePosix with the same functions under their POSIX names:

| Folder | What it has | State |
|---|---|---|
| [`memory/`](memory/README.md) | direct and flexible memory, pools, `mmap`, and the questions about all of it | written, tested |
| [`threads/`](threads/README.md) | threads, attributes, keys, mutexes, conditions, reader-writer locks, barriers | written, tested |
| [`sync/`](sync/README.md) | semaphores, event flags, event queues, `kevent`, `_umtx_op` | written, tested |
| [`files/`](files/README.md) | descriptors, paths and mounts, directories, devices, asynchronous requests, `poll` | written, tested |
| [`process/`](process/README.md) | parameters, modules at run time and libSceSysmodule, errno, random numbers, `sysctl`, the end, the `syscall` instruction; libSceRandom, libSceCoredump, libSceOpenPsId | written, tested |
| [`exceptions/`](exceptions/README.md) | signals between threads, which a garbage collector needs; masks, `sigwait` | written, tested |
| `time/` | clocks and sleeping. The calendar (libSceRtc) is missing | written, tested |

The other libraries. Of a folder that is missing, every import stops the title with its name:

| Folder | Libraries | State |
|---|---|---|
| `fiber/` | libSceFiber, libSceUlt | missing |
| `libc/` | libSceLibcInternal | missing |
| `service/` | libSceSystemService, libSceUserService | the local user, and whether the title is in the background; the functions missing |
| `save_data/` | libSceSaveData and its dialog | missing |
| `app/` | libSceAppContent, libScePlayGo, libSceGameLiveStreaming and others with little to do | missing |
| `dialogs/` | libSceCommonDialog, libSceMsgDialog, libSceErrorDialog, libSceImeDialog, libSceIme | missing |
| `font/` | libSceFont, libSceFontFt, libSceFreeTypeOt | missing |
| `media/` | libSceAvPlayer, libSceVideodec, libScePngDec, libSceJpegDec, libSceZlib | missing; a host program can already give its own video decoder (`nue_legacy/ps4/system/media.hpp`) |

A function that is missing stops the title with its name when it is called. `tools/` has the way to know beforehand.

## What a title imports

    nue_ps4_imports <eboot.bin or prx>...

prints a table in Markdown for each library that the images import from, with every function and its state here, and the totals at the end. It is built with the module on machines that run what
they build, and knows the parts of the layer that this build has. [`process/README.md`](process/README.md) says more.

## Differences from the console

Each folder's README has its own. Those that reach over several:

- A thread is interrupted, suspended or cancelled at its next call of the system, not at once: [`exceptions/README.md`](exceptions/README.md) says what that means.
- The functions of `time/` that sleep are not such a call yet.
- Processor time of a thread counts as if it always ran.
- Realtime has the host's millisecond; below that only the order is right.

## Tests

In `tests/legacy/ps4/system`: `test_time`, `test_kernel_memory`, `test_pthread`, `test_pthread_sync`, `test_sync`, `test_equeue`, `test_files`, `test_aio`, `test_process`, `test_exceptions`.
`nue_test_legacy_ps4_system_imports` runs the tool.
