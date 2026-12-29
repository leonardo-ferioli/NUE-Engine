# system/ps: threads and the process

`PsCreateSystemThread` `PsCreateSystemThreadEx` `PsTerminateSystemThread` `PsSetCreateThreadNotifyRoutine` `PsQueryStatistics`. What a title does with a thread that is there
(priorities, suspension, APCs) is in [`ke/`](../ke/README.md).

| | |
|---|---|
| a new thread | stack (at least 12 KiB), thread-local storage and extension as asked; an object with a handle, and its id is a second handle, as on the console. The block a title sees has its process, its dates, its timer and its suspend objects |
| its end | the notify routines, its APCs (rundown), its mutants (abandoned), its timers with an APC; then whoever waits for it goes on. Its memory goes with the last reference |
| notify routines | up to 8, called in the thread that creates and in the one that ends |
| the process | one `KPROCESS`, normal priority 8, slices of 20 ms, with the list of its threads |
| `PsQueryStatistics` | threads and handles, counted when it is asked |

Accepted and ignored: a thread for the debugger is a thread as any other; the log says it once.

Missing: nothing of the five. A thread that ends with file requests on the way waits for them; that is [`io/`](../io/README.md)'s.

Where it differs from the console: the threads that the console's kernel has for itself do not exist, so `PsQueryStatistics` counts fewer.

Tests: `nue_test_legacy_xbox_system_threads_life` (creation, the contents of the block, end, nothing left over, notify routines, statistics, an end inside an APC) and
`nue_test_legacy_xbox_bridge_processor` for the processor below.
