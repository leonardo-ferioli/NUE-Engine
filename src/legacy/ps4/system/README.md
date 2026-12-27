# ps4/system: libkernel and the system libraries

The functions a title imports from the console's own modules, over NUE. One folder per subject; `module.hpp` lists them and says which library each answers for. `time/exports.cpp` shows the
shape: functions with their real names and the console's types, a table, `add_<folder>()`.

## Coverage

| Folder | Libraries | State |
|---|---|---|
| `time/` | libkernel, libScePosix | clocks and sleeping: written, tested. The calendar (libSceRtc) missing |
| `memory/` `threads/` `sync/` `files/` `process/` `exceptions/` | libkernel, libScePosix, libSceSysmodule | missing |
| `fiber/` | libSceFiber, libSceUlt | missing |
| `libc/` | libSceLibcInternal | missing |
| `service/` | libSceSystemService, libSceUserService | the local user, and whether the title is in the background; the functions missing |
| `save_data/` `app/` `dialogs/` | libSceSaveData, libSceAppContent, libScePlayGo, the dialogs | missing |
| `font/` | libSceFont, libSceFontFt, libSceFreeTypeOt | missing |
| `media/` | libSceAvPlayer, libSceVideodec, libScePngDec, libSceJpegDec, libSceZlib | missing; a host program can already give its own video decoder (`nue_legacy/ps4/system/media.hpp`) |

A function that is missing stops the title with its name when it is called.

## Differences from the console

- Processor time of a thread counts as if it always ran.
- Realtime has the host's millisecond; below that only the order is right.

## Tests

`time`.
