# system/ke: waits, timers, APCs, DPCs, levels

99 of the kernel's exports: everything that makes a thread wait, wakes it, or decides who runs. Threads themselves (making, ending) are in [`ps/`](../ps/README.md); the
processor that runs them, as fibers of one host thread, is `bridge/processor.hpp`.

`dispatcher.hpp` is what the rest of the kernel uses. Its work is in `waits`, `objects`, `timers`, `apcs` and `queues`; the other files are the exports, one subject each
(`ke.hpp` has the list).

## Implemented

| | |
|---|---|
| `KeWaitForSingleObject` `KeWaitForMultipleObjects` `NtWaitForSingleObject` `NtWaitForSingleObjectEx` `NtWaitForMultipleObjectsEx` `NtSignalAndWaitForSingleObjectEx` `KeDelayExecutionThread` | any and all, up to 64 objects; relative and absolute limits in 100 ns; alertable or not; abandoned mutants. Who raises a state gives the object to the first thread that can go on, at once: nobody can take it in between |
| events, mutants, semaphores | by address (`Ke...`) and by handle (`Nt...`), with names. `SignalState` is in the title's memory and nowhere else |
| timers | by address with a DPC, by handle with an APC; once and periodic; due at the exact time of the clock |
| `NtSetSystemTime` | absolute waits and timers move with the date, relative ones do not |
| APCs | user ones in alertable waits; the kernel's normal and special ones in a thread that runs, is ready or waits; critical regions and IRQL 1 hold them back; the rundown routine at a thread's end |
| alerts | `KeAlertThread` `KeTestAlertThread` `KeAlertResumeThread`, for both modes |
| `KQUEUE`, completion ports, device queues | with the number of threads that may work at the same time: one that waits for something else lets another in |
| priorities, suspension | the base relative to the process, saturation at +-16; a thread that is suspended in a wait takes nothing and waits anew afterwards |
| IRQL | 2 and above: no other thread, no DPC, no timer, no end of a wait; a line's level and above: not that line |
| DPCs, interrupt objects | one routine for each line; a DPC runs at once at IRQL 0 and 1 |
| `KeSaveFloatingPointState` `KeRestoreFloatingPointState` | the control words and an empty unit in between |
| `KeQueryInterruptTime` `KeQuerySystemTime` `KeQueryPerformanceCounter` `KeQueryPerformanceFrequency` `KeStallExecutionProcessor` | 3.375 MHz for the counter |
| `Interlocked...` | five |

## Accepted and ignored

- `KeBoostPriorityThread` and the increments of `KeSetEvent`, `KeReleaseSemaphore` and the others do nothing while `Processor::boosts` is off, which is the default. `KeSetDisableBoostThread`
  keeps its flag either way.
- `NtSetTimerEx` with `Resume`: the timer is set and the answer is `40000025`, as on a machine that cannot be woken.
- `KeInitializeInterrupt` leaves `DispatchCode` empty. The mode and the sharing flag are kept in the object; a second routine on a line is refused.

## Missing

`NtUserIoApcDispatcher` asks the kernel's own `RtlNtStatusToDosError` for the error of a call that failed. While `rtl/` does not provide it, a title whose `ReadFileEx` fails stops with
that name. Calls that succeed do not need it.

## Where it differs from the console

- **Places where something comes in.** Interrupts, DPCs, kernel APCs and other threads come in at safe points (a backward branch, a kernel function), not between any two
  instructions. A race that the title loses once in a million frames does not happen here.
- **Boosts.** A thread that a console's kernel raises for a moment after a wait runs a little earlier there. With `Processor::boosts` the thread gets the increment, never above 13, and loses a
  step for each slice.
- **Slices** begin anew each time a thread gets the processor; the console goes on with what was left.
- **Periodic timers** do not make up for times that were missed because the IRQL was high or the host was busy: one time, late, and the next one a whole period later. Otherwise they do
  not drift.
- **`NtSetSystemTime`** does not write the clock chip: in the next run the date is the host's again.
- **`KeWaitForMultipleObjects`** with more than 64 objects answers `C000000D`; the console stops with a bug check. For all of several objects, one that is named twice is taken once.
- **Raising the IRQL to a lower one** is a line of the log; the console stops.
- **`KeSaveFloatingPointState`** keeps the control words, not the registers: the registers of whoever was interrupted are put back in any case.

Not measured: how often a title's main loop changes threads on a console, and with it whether the default for the boosts is the right one.

## Where the behaviour comes from

Structures and prototypes are nxdk's (CC0-1.0). The rules of waits, queues, APCs and alerts are those of the documented Windows kernel this one descends from; where the console differs,
Cxbx-Reloaded and nboxkrnl (GPL) were read and nothing of them was copied.

## Tests

On a clock that gives the same run every time, through the address in the import table. The order in which things happen is compared as a string of letters.
All of them run in CI (`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64. No title of the console has run on this part yet.

| `nue_test_legacy_xbox_system_...` | |
|---|---|
| `waits_order` | who goes on, in which order, for each kind of object; limits to the exact time; pulses |
| `waits_many` | any, all, the same object twice, abandoned mutants, status codes |
| `waits_handles` | the same objects by handle and by name; signal and wait in one step |
| `waits_queues` | `KQUEUE` and its number of threads, completion ports, device queues |
| `timers` `timers_handles` | exact times, periods, a held level, APCs, a new date |
| `threads_apc` | both modes, critical regions, alerts, the end of a thread |
| `threads_levels` | threads, DPCs and interrupts against the IRQL; rounding and registers around a DPC |
| `threads_turns` | priorities, slices, suspension |
| `threads_exports` | that the 104 exports of this folder and `ps/` are there; `Interlocked...`; the headers of new objects |
