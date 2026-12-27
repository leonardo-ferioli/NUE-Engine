# legacy_xbox_system: the kernel of the Xbox

The 371 exports a title can import, written for NUE. Option `NUE_WITH_LEGACY_XBOX_SYSTEM`, target `nue::legacy_xbox_system`. `kernel.hpp` says how a function of the
kernel is written and which folder has which family.

An export that is not there stops the title with its name when it is called: `xboxkrnl: NtCreateFile (ordinal 190) is not implemented (called from 00012345)`.

## Coverage

| Family | State |
|---|---|
| objects, handles, names (`ob/objects`) | implemented, without exports |
| `DbgPrint`, `HalReturnToFirmware`, `InterlockedIncrement`, `InterlockedDecrement`, the object types, `KeTickCount` (stands still) | implemented |
| waits that do not have to wait, events, mutants, semaphores (`ke/dispatcher`) | implemented, without exports; a wait that has to wait, timers, APCs and completion ports stop the title |
| everything else | missing |

The kernel's keys are zeros unless the host program supplies them (`SystemConfig`): NUE has none.

## Tests

`objects`: the object manager and the kernel's printf. `waits`: what a wait takes from each type of object. `core_exports`: every export has one owner; the list of the
missing ones is in its output. `nue_test_legacy_xbox_title_*` (`tests/legacy/xbox/title/`): whole titles made by the test.
