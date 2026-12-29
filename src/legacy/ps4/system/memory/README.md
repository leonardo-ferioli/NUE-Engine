# system/memory

The memory of a PlayStation 4 title as libkernel gives it: direct memory (physical, allocated and mapped in two steps), flexible memory (private pages out of a budget), plain address
space, memory pools, `mmap`, and the questions about all of it. The bridge (`nue_legacy/ps4/bridge/memory.hpp`) has the addresses and the pages; this folder has the books of what each
range is.

| file | what it has |
|---|---|
| `memory.hpp` | what the other parts of the system layer use: `note_range`, `forget_range`, `find_range` |
| `types.hpp` | flags, memory types, the structures a title reads |
| `range_book`, `direct_book` | the two books: virtual ranges, and physical memory with the blocks of the pools. They touch no memory |
| `books`, `pool_books` | the books and the window changed together, under one lock |
| `limits` | how much direct and flexible memory there is, from the program's parameters; the edition of the SDK |
| `direct`, `flexible`, `queries`, `mmap`, `batch`, `pool` | the functions, by subject; declared in `functions.hpp` |
| `file_views` | files shown by `mmap` |
| `exports.cpp` | the tables |

Two locks are never held together: that of the books, and that of the file views. `limits()`, `adopt_images()` and the functions of `files/` are called without either, because they
take locks of their own.

## Functions

Libraries: `libkernel` has all of them, and `libkernel_unity` the same table. `libScePosix` has the POSIX names. `libkernel_dmem_aliasing`, `_aliasing2`, `_aliasing2_for_dev` and
`_aliasing3` have `sceKernelEnableDmemAliasing`; `libkernel_avlfmem` has `sceKernelAvailableFlexibleMemorySize`; `libkernel_mmap` has `mmap` and `sceKernelMmap`;
`libkernel_pre250mmap` has `sceKernelMapDirectMemory`, `sceKernelMapNamedDirectMemory` and `sceKernelBatchMap` as they were before 2.50.

| functions | state |
|---|---|
| `sceKernelGetDirectMemorySize`, `AllocateDirectMemory`, `AllocateMainDirectMemory`, `ReleaseDirectMemory`, `CheckedReleaseDirectMemory`, `AvailableDirectMemorySize`, `DirectMemoryQuery`, `GetDirectMemoryType`, `SetDirectMemoryType` | implemented |
| `sceKernelMapDirectMemory`, `MapNamedDirectMemory`, `MapDirectMemory2`, `InternalMapDirectMemory`, `InternalMapNamedDirectMemory` | implemented |
| `sceKernelEnableDmemAliasing`, `EnableDmemAliasing2` | accepted: always on where the host can show memory twice |
| `sceKernelMapFlexibleMemory`, `MapNamedFlexibleMemory`, `MapNamedSystemFlexibleMemory`, `ReleaseFlexibleMemory`, `AvailableFlexibleMemorySize`, `ConfiguredFlexibleMemorySize` | implemented |
| `sceKernelReserveVirtualRange`, `SetPrtAperture`, `GetPrtAperture` | implemented; the renderer does not read the apertures |
| `sceKernelVirtualQuery`, `QueryMemoryProtection`, `IsStack`, `SetVirtualRangeName`, `ClearVirtualRangeName`, `GetPageTableStats` | implemented |
| `sceKernelMmap`, `Munmap`, `Mprotect`, `Mtypeprotect`, `Msync`, `Mlock`, `Munlock`; `mmap`, `munmap`, `mprotect`, `msync`, `mlock`, `munlock`, `getpagesize` | implemented |
| `sceKernelMlockall`, `Munlockall`, `mlockall`, `munlockall`, `madvise` | accepted: the arguments are checked, and nothing follows |
| `sceKernelBatchMap`, `BatchMap2` | implemented |
| `sceKernelMemoryPoolExpand`, `Reserve`, `Commit`, `Decommit`, `Move`, `Batch`, `GetBlockStats` | implemented |
| `mincore`, `sceKernelVirtualQueryAll`, `ClearGameDirectMemory`, `ProtectDirectMemory`, `AllocateDirectMemoryForMiniApp`, `SuspendDirectMemoryRelease`, `ResumeDirectMemoryRelease`, `MapSanitizerShadowMemory`, `AllocateTraceDirectMemory`, `MapTraceMemory` | missing: a title that calls one stops with its name. They are the system's own and its tools' |

Some answers depend on the SDK the program was made with: a fixed address of 0 is ignored before 1.70 and an error since; direct memory is mapped with the rules of `mmap` before 2.50;
too much flexible memory is `EINVAL` before 3.50 and `ENOMEM` since; `sceKernelQueryMemoryProtection` answers for a whole pool before 10.00 and for its blocks since. Without a program,
the newest rules count.

## Where it is not the console

Memory shown and counted:

- Direct memory can be mapped twice without `sceKernelEnableDmemAliasing`; the console says `EBUSY`. Where the host cannot show the same memory at two addresses (`space().aliases`) the
  second mapping is `EBUSY`, and the log says which memory and where it is.
- Images, and the stacks that the layer makes, are in the queries and not in the budget of flexible memory: a title sees a little more of it available.
- A title cannot unmap or map over the stack of a running thread. `sceKernelMunmap` leaves it and answers 0, a mapping answers `ENOMEM`; both write a line in the log. A thread finds its
  own stack in the queries, and those of others only if whoever made them has called `note_range`.
- The search for a free place begins at the hint, or where the console begins, and goes on from the start of the window when nothing is free behind it.
- Names that the title does not give are `anon`; on the console they have the caller's address behind them. Since that address also keeps ranges apart there, two neighbours that differ in
  nothing else are one range here.
- The numbers of `sceKernelGetPageTableStats` are counted from the title's mappings, out of 8192 tables of 2 MiB for each processor. The console's totals are not known here.
- A program that asks for more than 448 MiB of flexible memory gets 448 and a line in the log. The console does not start it.

Memory pools:

- Direct memory that belongs to a pool cannot be released: `EBUSY`, and a line in the log. What the console answers is not known here.
- The arguments of `sceKernelMemoryPoolMove` are taken to be in the order of the batch entry (to, from, size). No title that calls it has been seen.
- When there are not enough flushed blocks, all cached ones are flushed at once.

`mmap`, `mlock`, `madvise`:

- A view of a file is a copy read when it is mapped. A shared one that the title may write into goes back into the file with `msync`, `munmap` or another mapping over it, all of it and
  never behind the end of the file; one that it was never allowed to write into does not. What changes in the file afterwards does not come into the view.
- Files are reached through the layer's own `sceKernelFstat`, `sceKernelPread`, `sceKernelPwrite`, `sceKernelFcntl`, `sceKernelDup` and `sceKernelClose` (`files/`). Without them, `mmap` of a
  file is `EBADF` with a line in the log. Devices and other things that are not files are `ENODEV`.
- `mlock` looks whether the memory is there, and `madvise` whether the advice exists. Neither changes anything.

Failures of the host: when it runs out of memory in the middle of a mapping at a fixed address, what was there is gone too. A null pointer for a result is `EFAULT` wherever the console
would write through it.

## Tests

`tests/legacy/ps4/system/test_kernel_memory.cpp` calls the functions as a title does, by NID through the tables: the life of direct memory and of its mappings, with every error; flexible
memory, its budget and its zero pages; reservations, names, stacks and noted ranges; batches; `mmap` with a file system of one file; pools; page tables; 700 random operations against a
model of pages, where every page is asked for after each of them; and a program of SDK 1.50 that asks for 128 MiB of flexible memory. The offsets of the structure that
`sceKernelVirtualQuery` fills in are read as bytes. The program then starts itself twice more: everything again on a window that shows memory at one address only, and the faster model of
the console with its larger direct memory.

They cannot say whether the model is right about the console: the errors and the rules by SDK come from published research and from the source of FreeBSD, and no console has been asked.
