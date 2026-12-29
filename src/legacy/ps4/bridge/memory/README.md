# ps4/bridge/memory: the window a title lives in

Address space and pages, below 1 TiB and at the console's own addresses where the host has them free. Public functions: `nue_legacy/ps4/bridge/memory.hpp`. What a range means to the
title (direct, flexible, names, queries) is `src/legacy/ps4/system/memory`.

| File | |
|---|---|
| `space.cpp` | the window of the process: the functions of the header |
| `window.*` | reservations, changes of pages, readers from outside |
| `placement.cpp` | where the window is |
| `pages.hpp`, `ranges.hpp`, `holds.*` | what each page is, readable without a lock; sets of addresses; who is reading |
| `host.hpp` | what is asked of the host, and one file for each way of doing it |

## Which host does what

| Host | How | The same bytes at two addresses |
|---|---|---|
| Windows 10 1803 and later (`host_windows.cpp`) | a section over the page file, only reserved (`SEC_RESERVE`); the window is placeholders that views and private memory take the place of | yes |
| Linux (`host_linux.cpp`) | `memfd_create`, `mmap` over the reservation | yes |
| Android 8 and later (`host_linux.cpp`) | the same with `ASharedMemory_create`, because an app's filter of system calls may not let `memfd_create` pass | yes; compiled only |
| macOS, iOS (`host_apple.cpp`) | memory entries of 1 GiB, `vm_map` over the reservation | yes; no CI job builds this module there |
| anything else, or when the above fails (`host_region.cpp`) | `nue/vm.h` | no: `Space::aliases` is false, a second mapping of a range that is mapped fails |

The choice is made when the window is made: Windows goes through every operation it needs once, on 64 KiB, before it is trusted. The log says which it is and why.
`SpaceConfig::aliases = false` asks for the last one. In every one of them physical memory keeps what it holds while it is not mapped.

Where the window is: everything free from `0x2'0000'0000`, where the console puts what is mapped without an address, to the end of the user area at `0xFC'0000'0000`, in as many pieces as the
host leaves (Windows has stacks and heaps there). `Space::base` and `size` are the largest piece, `missing_addresses()` and the log say what a title cannot have at a fixed address. An exact
address outside the pieces (a program linked at `0x400000`, a hole that has closed since) is asked of the host at that moment. Where the whole process is below 1 TiB (iOS, Android with 39
bits) it is the largest free range, less up to 64 GiB, or a quarter, for the process. Pages of the host larger than 16 KiB are refused with a message.

## Taking memory away while somebody reads it

`hold_memory` takes no lock: a reader writes its range into a slot and then looks at the pages; whoever takes memory away marks the pages first and then looks at the slots. A call waits only
for readers of the very bytes it takes away. Whoever asks for bytes that somebody is waiting to take away waits for the outcome, or gets no at once if it holds something already, because
then the two would wait for each other. To take away what the same thread is holding stops the program with a message.

Windows takes a view away as a whole. A part of one goes in three steps: the view is unmapped, cut, and the rest is mapped again. A view is therefore at most 2 MiB, readers of the rest are
waited for, but for no more than 50 ms, and any thread that touches the rest in that moment waits in an exception handler and goes on.

## Coverage

| | State |
|---|---|
| Reserve, release, commit, protect, decommit; physical memory mapped, mapped over, unmapped whole or in part | written, tested on Windows, Linux x64 and Linux ARM64, with aliases and without |
| `hold_memory` | the same |
| The pieces of the window, exact addresses | the same: the test demands the whole user area on Linux, and 15 parts of 16 on Windows, where the stacks of the process are in it |
| A program linked at `0x400000` | the same; whether the host has it free is luck, and the test takes both answers |
| The place on hosts with 39 bits | the choice is tested, on lists of ranges like theirs; no such host has run it |
| Android, macOS, iOS | written; the Android file is compiled |
| Hosts with pages larger than 16 KiB | the refusal is tested, on the number |

## Differences from the console

- Physical memory that was once mapped stays charged to the process on Windows (a page of a section cannot be given back alone); on the other hosts it weighs what was written to it. Nothing clears
  it: a title that allocates again finds what was there. If the system layer wants zeros, it writes them.
- Execution protection is reading. The GPU's bits give the same access to the host as the CPU's.
- Without aliases, mapping over a range is not one step: a thread of the title that touches it at that moment sees it gone. On Windows with aliases, a system call that reads a neighbour's
  bytes in the moment of the cut fails, since only threads can wait.
- A process with a limit on its addresses (`RLIMIT_AS`) gives half of it to the window.

## Tests

`nue_test_legacy_ps4_bridge_memory` asks the system, not the books, what can be done with a page: `VirtualQuery` on Windows, a pipe elsewhere.

| Case | |
|---|---|
| `views` | up to three views of the same bytes with protections of their own, and a ring |
| `content_stays` | unmapped and mapped again, in parts, over private memory, over itself |
| `end_of_the_window` | the last page, what goes past it, the GPU's limit, alignment, parts given back |
| `random_calls` | 9,000 calls on 80 pages against a model; every page looked at after each |
| `who_waits` | which calls wait for a reader and which do not, readers that ask in between, a hold in a hold, more than the slots there are at first |
| `neighbours_stay` | threads that hold nothing read and write next to what is unmapped, and in what is mapped over |
| `readers_and_takers` | three readers and two threads that change the same pages |
| `this_host`, `refusals`, `ranges`, `small_address_spaces` | the window with the defaults, wrong calls, the set of ranges, the choice of a place |
| `cost_of_a_hold` | prints what a hold of 16 KiB, 256 KiB and 8 MiB takes; no limit, because machines differ |
