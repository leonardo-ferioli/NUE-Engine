# system/mm: memory

The 32 exports by which a title gets, gives back and asks about memory. `mm.hpp` says which file has what. Pages, and the count of them, are `Memory`'s
([`bridge/memory.hpp`](../../../../../include/nue_legacy/xbox/bridge/memory.hpp)).

## One count of RAM

The console has 16384 pages of 4 KiB for everything. So has this layer: a page that a title commits, a block of the pool, a stack, a thread's record and a piece for the
graphics chip all come out of the same number, and `NtAllocateVirtualMemory` answers `C0000017` when it is used up.

| Pages (64 MiB) | |
|---|---|
| `0000` | never given out: the title's pushbuffer begins with a jump there |
| `0010` | the header of the kernel's executable, readable at `0x80010000` |
| `0011` to `3FDF` | everybody's. Pieces (`MmAllocateContiguousMemory`) from the top down, all others from the bottom up |
| `3FE0` to `3FEF` | the graphics chip's instance memory. `MmClaimGpuInstanceMemory` keeps what Direct3D asks for and frees the rest, but not for pieces |
| `3FF0` to `3FFF` | the page database: 4 bytes for each page. Nothing is written there |

With 128 MiB the last two are `7FD0` to `7FDF` and `7FE0` to `7FFF`.

A page below `0x80000000` or at `0xD0000000` lies at its own place in the host's memory. It has a physical address all the same, and `PhysicalMemory`, by which the chips read,
finds it. When a piece needs its place, only its number changes: nothing is copied. A page that is locked (`MmLockUnlockBufferPages`, `MmLockUnlockPhysicalPage`) keeps it.

## Implemented

| | |
|---|---|
| `NtAllocateVirtualMemory` | reserve (base down to 64 KiB, size up to 4 KiB), commit, both; without an address the lowest hole from the place that was freed last, then downwards; `MEM_TOP_DOWN`; limits by zero bits; every status |
| `NtFreeVirtualMemory` | decommit; release of a whole range or, unlike Windows, of a part of it |
| `NtProtectVirtualMemory` `NtQueryVirtualMemory` | protections are read back as the page table has them: `PAGE_EXECUTE_READ` as `PAGE_READONLY`. The executable's range is there from the start |
| `MmAllocateContiguousMemory` `MmAllocateContiguousMemoryEx` `MmFreeContiguousMemory` `MmQueryAllocationSize` | limits, alignment, protection with the ways to cache; pages in the way move |
| `MmPersistContiguousMemory` | marks pages for the next executable. It gets a memory of its own here, so the program that starts it carries them over: `Memory::persistent`, `Memory::restore` |
| `MmClaimGpuInstanceMemory` | above |
| `MmAllocateSystemMemory` `MmFreeSystemMemory` `MmCreateKernelStack` `MmDeleteKernelStack` | whole pages at `0xD0000000`; an address without a page below a stack |
| `MmGetPhysicalAddress` `MmIsAddressValid` `MmLockUnlockBufferPages` `MmLockUnlockPhysicalPage` `MmMapIoSpace` `MmQueryAddressProtect` `MmSetAddressProtect` | |
| `MmQueryStatistics` | the 36 bytes, from the count above |
| `ExAllocatePool` `ExAllocatePoolWithTag` `ExFreePool` `ExQueryPoolBlockSize` | blocks up to 4080 bytes share pages, larger ones have their own; a tag before the block |
| `MmDbgAllocateMemory` `MmDbgFreeMemory` `MmDbgQueryAvailablePages` `MmDbgWriteCheck` `MmDbgReleaseAddress` | |

Accepted, and nothing more: `MEM_RESET` (as on the console); `MEM_NOZERO` (the pages are zero); `MmUnmapIoSpace`, because `MmMapIoSpace` makes nothing.

Missing: no program of this repository starts a title's next executable yet, so nothing calls `persistent` and `restore` but the test.

## Where it differs from the console

- The memory of a page that a title has freed may stay in the host until somebody else gets the address (`Memory` keeps short runs). A title that reads there finds the old
  bytes; the console raises an access violation.
- Protections are kept and answered, not enforced. A store to a read-only page succeeds, and a guard page raises nothing. The host's pages are not always 4 KiB, and recompiled
  code would need a check at every access.
- `0x80000000` + the physical address of a page of the user region shows other bytes than the page: that part of the window is separate memory in the host. The console shows
  the same ones. A title that needs this maps the address with `MmMapIoSpace`, which gives the page's own address here.
- `MmMapIoSpace` of RAM gives an address where the bytes already are, instead of a new one in the system region. Pages that do not lie in a row there give 0 and a line in
  the log.
- The count has no pages for page tables (the console takes one for every 4 MiB of addresses in use) and one instead of all for the kernel's executable, so a title finds a
  little more free than on the console. A thread takes at least 64 KiB of stack here instead of 12.
- An executable takes all its pages when it is loaded. The console gives pages to a section that is not preloaded when `XeLoadSection` is called.
- The pool, system memory and pieces are zeroed. The console gives them as the last owner left them, pieces included.
- A piece is first looked for among free pages, and only then among those that can move; the console takes the highest place where every page is free or can move. The addresses
  differ when RAM is in small parts.
- Memory of development kits lies in the system region and comes from the same RAM. The kit has it at `0xB0000000`, where this layer has the kernel's functions.
- Blocks of the pool begin on 16 bytes instead of 8.
- A free that names nothing leaves a line in the log. The console stops, or damages its tables.

## Where the behaviour comes from

nboxkrnl (GPL-2.0-or-later, commit `1dbd61a5f4f0d6688f6e81201e55ca431cdc9b7f`: read, not copied) for the rules, the status codes, the search and the layout of the last pages;
xbox_kernel_test_suite (GPL-3.0, commit `81d728603776b3564c1fa9b65ba55e5d6d7a5772`: read, not copied) for what a console answers to `MmAllocateSystemMemory` and
`MmFreeSystemMemory`. No console was at hand: what neither of them says is a guess, and these are:

- the old protection that `NtProtectVirtualMemory` gives is the first page's;
- a decommit with size 0 wants the base of the range, as a release does;
- an alignment of a piece that is no power of two gives none.

## Tests

All of them run in CI (`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64. No title has run over them.

| Test | |
|---|---|
| `nue_test_legacy_xbox_bridge_memory` | `Memory`: pages of every region, 20000 blocks in no order, moving, 128 MiB used up, pieces for the next executable |
| `nue_test_legacy_xbox_system_memory_virtual` | the four functions of virtual memory, a table row for each status |
| `..._memory_heap` | a heap that grows and shrinks, RAM that runs out and comes back, an executable's range |
| `..._memory_contiguous` | limits, alignment, the three views of a page, locked pages, instance memory, the kernel's header |
| `..._memory_pool` | pool, system memory, stacks, statistics, development kits |
