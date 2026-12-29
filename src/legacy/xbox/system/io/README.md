# system/io: files, drives, devices

44 of the kernel's exports: `Nt...File`, `Io...`, `Fsc...`. The console's drives are folders of NUE's virtual file system. Nothing asks the host before the title does.

| Name | What it is here |
|---|---|
| `\Device\CdRom0` | `SystemConfig::disc`; read only |
| `\Device\Harddisk0\Partition1` to `5` | the folders `Partition1` to `5` of `SystemConfig::hard_disk`, made when something is written |
| `\Device\Harddisk0\Partition0` | the disk without a file system: the file `Partition0.bin`, which grows as far as somebody writes; behind it zeros |
| `\??\D:` | the directory of the running executable: from the launch data page, or `SystemConfig::executable` |
| the other letters | made by the title's own start code, with `IoCreateSymbolicLink` |
| `\Device\MU_0` to `7` | not there: no memory units |

The files, one subject each: `volume.hpp` (what is open) with `names` `nodes` `marks` `space` `raw`; `requests.hpp` (a request from its call to its end); one `.cpp` for each group
of exports; `irps.hpp` for requests as drivers have them.

## Implemented

| | |
|---|---|
| `NtCreateFile` `NtOpenFile` `IoCreateFile` `NtDeleteFile` | the six dispositions with what each says it did, access, sharing, the create options, a root directory, attributes, room asked for, delete on close |
| `IoCheckShareAccess` `IoSetShareAccess` `IoRemoveShareAccess` | the console's `SHARE_ACCESS` and the bits of the file object |
| `NtReadFile` `NtWriteFile` `NtFlushBuffersFile` | synchronous and overlapped, position, append, end of file, whole sectors for unbuffered files; event, APC, the file itself, completion port |
| `NtReadFileScatter` `NtWriteFileGather` | a page of memory for each 4 KiB |
| `NtQueryInformationFile` `IoQueryFileInformation` `NtQueryFullAttributesFile` | classes 4, 5, 6, 7, 9, 14, 16, 17, 18, 34, 35. 21 and 22 answer as FATX does: it has neither |
| `NtSetInformationFile` | classes 4, 10, 13, 14, 16, 19, 20, 30. 11 (a second name) is refused, as by FATX |
| `NtQueryDirectoryFile` | classes 1 and 12, with a mask; one entry for each call |
| `NtQueryVolumeInformationFile` `IoQueryVolumeInformation` | classes 1, 3, 4, 5 |
| `NtDeviceIoControlFile` `NtFsControlFile` `IoDismountVolume` `IoDismountVolumeByName` | geometry, partition, verify, the question whether the disc is a genuine one (yes), dismount |
| a volume opened as a file | formatting as the SDK does it: superblock, table, dismount. A new superblock empties the folder |
| device objects, IRPs, `IoStartPacket` | for a driver of the title's own, and to the kernel's own devices, which read and write sectors and know the control codes above |
| `FscGetCacheSize` `FscSetCacheSize` `FscInvalidateIdleBlocks` | a number |

**Overlapped reads do not stop the title.** They go to NUE's I/O threads; the end comes back to the processor's thread at a safe point. On a stepped clock a read is done at once and ends
half a millisecond and 50 ns for each byte later, so a run is the same each time. A long read on a synchronous file lets the other threads run.

**What the host has no place for**, attributes and dates that the title set, is in the text file `Partition<n> marks.txt` beside the folder. If something else changed the file since then, the
file's own date holds. Names that Windows keeps for itself (`aux`, a `.` at the end) get `%` and two digits on every host, so a folder of saves can move.

## Accepted and ignored

- The size of the file cache: the host caches files, and none of the title's memory is taken for it.
- `IoMarkIrpMustComplete`: the mark is kept in the request, one line of the log when it ends. What the console does with it is not known here.
- `FILE_WRITE_THROUGH`, `FILE_SEQUENTIAL_ONLY`: kept, and shown by class 16.
- The access that a control code asks for in its bits is not compared with the handle's.

## Missing

- Files on a device of the title's own: `C000000E` and a line of the log. Its driver is reached by requests (`IofCallDriver`), not by `NtCreateFile`.
- Classes 2 and 3 of `NtQueryDirectoryFile` answer `C0000003`: nothing says that the console's file systems have them.
- Control codes other than those above answer `C0000010` with one line for each.
- Memory units, and sectors of the disc (`C0000185` with a line): the disc is its files.

## Where it differs from the console

- **Behind the superblock** a partition read as sectors is zeros, and what is written there is lost, with a line. The table and the directories of a real FATX volume are not shown.
- **Free space** is that of the console's partition, counted once from the folder, and never more than the host has. A directory's second cluster (from 256 entries on) is counted only then.
- **The thread that ends** waits for its reads; the console asks the driver to cancel them first.
- **Sizes and dates of a file on the disc** are the host's.
- **How long a read takes** is not the drive's: neither its speed nor its seeks are modelled.
- **Partition sizes** are those of a retail console with the 8 GB disk. `io::set_partition_bytes` changes one; `SystemConfig` has no field for it yet.

Not checked against a console: that a file opened for overlapped work without an event of its own is signalled at the end (that is NT's rule), the 40 bytes of a stack location (NT's
i386 headers pack them to 36), that a volume can be dismounted through any handle of it.

## Where the behaviour comes from

Records and numbers are nxdk's (CC0-1.0). The rules are those of the documented Windows kernel; for the order of the checks in FATX and in the disc's file system, nboxkrnl,
Cxbx-Reloaded and xbox_kernel_test_suite (GPL) were read, and nothing of them was copied.

## Tests

With a disc and a hard disk in a temporary folder, through the address in the import table, in threads of the title. All of them run in CI
(`legacy-x86`) on Linux and Windows on x86-64 and on Linux on arm64. No title of the console has run on this part yet.

| `nue_test_legacy_xbox_system_...` | |
|---|---|
| `files_create` | each disposition and what it says, the disc, names, directories, `IoCreateFile`, deleting |
| `files_sharing` | twelve pairs of opens; `SHARE_ACCESS` in a driver's hands |
| `files_data` | positions, ends, unbuffered files, scatter and gather, a long read and the other threads, what is on the host |
| `files_information` | each class with its shortest buffer, dates and attributes over two runs, sizes, deleting, renaming |
| `files_listing` | masks, restarts, short buffers, files that the console could not have |
| `files_overlapped` | an event that another thread waits on, the file, both kinds of APC, a user APC in the middle of a read, a completion port, a thread that ends, a run that repeats; eight reads at once by the host's threads on the host's clock |
| `drives` | the start code's order (links, volumes, first file), `D:`, volume classes, a full disk, formatting, sectors, control codes |
| `drives_devices` | requests to the disk, device objects, two drivers, packets, completion later and twice |
