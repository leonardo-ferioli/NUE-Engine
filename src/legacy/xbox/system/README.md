# legacy_xbox_system: the kernel of the Xbox

The 371 exports a title can import, written for NUE. Option `NUE_WITH_LEGACY_XBOX_SYSTEM`, target `nue::legacy_xbox_system`. `kernel.hpp` says how a function of the
kernel is written and which folder has which family.

Each of them has a function or a variable behind it. Over a bridge without this module a call stops the title with the name of what it called:
`xboxkrnl: NtCreateFile (ordinal 190) is not implemented (called from 00012345)`.

| Header | |
|---|---|
| `system/system.hpp` | `SystemConfig`: what the console's owner, its cables and the host program say; `System`: the kernel over a `Bridge` |
| `system/launch.hpp` | `next_title`: which file a title wants to start next, and how a host program does that |
| `kernel_types.hpp` | structures and status codes that a title sees |

By folder: 75 in `dbg`, `ex`, `hal`, `xe` and `av`, the 10 types of objects in `kernel.cpp`, 13 in `seh`, 99 in `ke`, 5 in `ps`, 32 in `mm`, 44 in `io`, 19 in `ob`, 57 in `rtl`, 17 in `xc`.
`core_exports` fails when one is missing.

## The exports, by family

*Answers*: does what the console does. *Accepts*: succeeds and does nothing more, because there is nothing it could act on. The larger folders have a README of their own, which says what
each export does, what is accepted and ignored, and where it differs from the console.

### `dbg`: the debugger that is not there

| Exports | |
|---|---|
| `DbgPrint` | a line of the log |
| `DbgPrompt` | asks `SystemConfig::on_prompt`; without it nobody answers: 0 characters |
| `DbgBreakPoint` `DbgBreakPointWithStatus` | exception `80000003`, which a handler may take or continue; without one the run ends with the title's return addresses |
| `DbgLoadImageSymbols` `DbgUnLoadImageSymbols` | a line of the log |
| `KdDebuggerEnabled` `KdDebuggerNotPresent` | 0 and 1 |
| `KiBugCheckData` | zeros |

### `ex`: what the kernel keeps for everybody

| Exports | |
|---|---|
| `KeTickCount` `KeInterruptTime` `KeSystemTime` `KeTimeIncrement` | move at every millisecond of the clock, all together, on their own: compiled code reads them in loops |
| `ExQueryNonVolatileSetting` `ExSaveNonVolatileSetting` | a table over `SystemConfig` (below) |
| `ExReadWriteRefurbInfo` | how often the console was switched on, since when; counts the runs whose title asks |
| `ExInitializeReadWriteLock` `ExAcquireReadWriteLockExclusive` `ExAcquireReadWriteLockShared` `ExReleaseReadWriteLock` | the counters in the title's memory are the console's |
| `ExInterlockedAddLargeInteger` `ExInterlockedAddLargeStatistic` `ExInterlockedCompareExchange64` | 64-bit integers |
| `ExfInterlockedInsertHeadList` `ExfInterlockedInsertTailList` `ExfInterlockedRemoveHeadList` | lists in both directions |
| `InterlockedPushEntrySList` `InterlockedPopEntrySList` `InterlockedFlushSList` | lists in one direction, with depth and sequence |
| `MmGlobalData` `ObpObjectHandleTable` | the kernel's own tables: every pointer leads to memory, the number of free pages is the true one, the rest is empty |

### `hal`: the board

| Exports | |
|---|---|
| `HalGetInterruptVector` | `30h` + line, level 26 - line |
| `HalEnableSystemInterrupt` `HalDisableSystemInterrupt` | open and mask a line whose routine stays connected. The mode (level, edge) is not looked at |
| `HalRequestSoftwareInterrupt` | gives out what waits now |
| `HalClearSoftwareInterrupt` | accepts: a request never waits |
| `HalReadSMBusValue` `HalWriteSMBusValue` | system controller (`20h`), Conexant encoder (`8Ah`), temperature sensor (`98h`), settings memory (`A8h`); elsewhere nobody answers: `C0000185` |
| `HalReadSMCTrayState` `HalEnableSecureTrayEject` `HalWriteSMCScratchRegister` | over the system controller |
| `HalReadWritePCISpace` | twelve devices with numbers, classes, interrupt lines and base addresses; a write of all ones to a base address gives the size; elsewhere all ones |
| `HalRegisterShutdownNotification` | the routines run when the title restarts or switches off the console, the highest priority first |
| `HalReturnToFirmware` `HalInitiateShutdown` | end the run, after `SystemConfig::on_exit` |
| `HalIsResetOrShutdownPending` | 1 while those routines run |
| `HalDiskCachePartitionCount` `HalDiskModelNumber` `HalDiskSerialNumber` | 3, `NUE HARD DISK`, `NUE` and the console's serial number |
| `HalBootSMCVideoMode` | the cable, in the system controller's numbers |
| `IdexChannelObject` | zeros: the console's disk driver, which is not here |
| `READ_PORT_BUFFER_UCHAR` `READ_PORT_BUFFER_USHORT` `READ_PORT_BUFFER_ULONG` | zeros, but for the power management timer at `8008h` |
| `WRITE_PORT_BUFFER_UCHAR` `WRITE_PORT_BUFFER_USHORT` `WRITE_PORT_BUFFER_ULONG` | accept; the log says which port |
| `PhyInitialize` `PhyGetLinkState` | `SystemConfig::link_state`; without it there is no cable. The state is asked again only when the title wants that |

### `xe`: the executable, and what console this is

| Exports | |
|---|---|
| `XeLoadSection` `XeUnloadSection` | the loader's: counted, and the first load copies the bytes |
| `XeImageFileName` | `\Device\CdRom0\` and `SystemConfig::executable` |
| `LaunchDataPage` | null, or a page with `SystemConfig::launch_data` |
| `XboxHardwareInfo` `XboxKrnlVersion` | a console that was sold, of the second series; 1.0.5838.1 |
| `XboxEEPROMKey` `XboxHDKey` `XboxSignatureKey` `XboxLANKey` `XboxAlternateSignatureKeys` `XePublicKeyData` | zeros, or what the host program supplies. NUE has no keys |

### `av`: the display

| Exports | |
|---|---|
| `AvSetDisplayMode` | 0 at once. The host program hears the picture's size, pitch and format, and its rate; the chip gets its address |
| `AvSendTVEncoderOption` | 6 what the television can do, 9 blank, 11 and 14 the encoder's filters, 12 and 13 the mode, 15 which half of the picture, 5, 16 and 17 zero. Accepts the signals for video recorders and televisions (1 to 4, 10, 18, 19); others are said in the log |
| `AvGetSavedDataAddress` `AvSetSavedDataAddress` | remember an address |

### `ob`, `mm`: object types

`ExEventObjectType` `ExMutantObjectType` `ExSemaphoreObjectType` `ExTimerObjectType` `IoCompletionObjectType` `IoDeviceObjectType` `IoFileObjectType` `ObDirectoryObjectType`
`ObSymbolicLinkObjectType` `PsThreadObjectType`: ten variables of `kernel.cpp`, with the letters and the header offset of the console and, of the procedures, those that are exports.
The object manager itself is [`ob`](ob/README.md).

### `seh`: exceptions ([README](seh/README.md))

`ExRaiseException` `ExRaiseStatus` `RtlRaiseException` `RtlRaiseStatus` `RtlUnwind` `RtlCaptureContext` `RtlWalkFrameChain` `RtlCaptureStackBackTrace` `RtlGetCallersAddress`
`KeBugCheck` `KeBugCheckEx` `RtlRip` answer; `RtlAssert` logs and returns.

### `ke`, `ps`: threads, waits, time (99 and 5; [README of `ke`](ke/README.md), [of `ps`](ps/README.md))

`InterlockedCompareExchange` `InterlockedDecrement` `InterlockedExchange` `InterlockedExchangeAdd` `InterlockedIncrement` `IoSetIoCompletion` `KeAlertResumeThread`
`KeAlertThread` `KeBoostPriorityThread` `KeCancelTimer` `KeConnectInterrupt` `KeDelayExecutionThread` `KeDisconnectInterrupt` `KeEnterCriticalRegion` `KeGetCurrentIrql`
`KeGetCurrentThread` `KeInitializeApc` `KeInitializeDeviceQueue` `KeInitializeDpc` `KeInitializeEvent` `KeInitializeInterrupt` `KeInitializeMutant` `KeInitializeQueue`
`KeInitializeSemaphore` `KeInitializeTimerEx` `KeInsertByKeyDeviceQueue` `KeInsertDeviceQueue` `KeInsertHeadQueue` `KeInsertQueue` `KeInsertQueueApc` `KeInsertQueueDpc`
`KeIsExecutingDpc` `KeLeaveCriticalRegion` `KePulseEvent` `KeQueryBasePriorityThread` `KeQueryInterruptTime` `KeQueryPerformanceCounter` `KeQueryPerformanceFrequency`
`KeQuerySystemTime` `KeRaiseIrqlToDpcLevel` `KeRaiseIrqlToSynchLevel` `KeReleaseMutant` `KeReleaseSemaphore` `KeRemoveByKeyDeviceQueue` `KeRemoveDeviceQueue`
`KeRemoveEntryDeviceQueue` `KeRemoveQueue` `KeRemoveQueueDpc` `KeResetEvent` `KeRestoreFloatingPointState` `KeResumeThread` `KeRundownQueue` `KeSaveFloatingPointState`
`KeSetBasePriorityThread` `KeSetDisableBoostThread` `KeSetEvent` `KeSetEventBoostPriority` `KeSetPriorityProcess` `KeSetPriorityThread` `KeSetTimer` `KeSetTimerEx`
`KeStallExecutionProcessor` `KeSuspendThread` `KeSynchronizeExecution` `KeTestAlertThread` `KeWaitForMultipleObjects` `KeWaitForSingleObject` `KfLowerIrql` `KfRaiseIrql`
`KiUnlockDispatcherDatabase` `NtCancelTimer` `NtClearEvent` `NtCreateEvent` `NtCreateIoCompletion` `NtCreateMutant` `NtCreateSemaphore` `NtCreateTimer` `NtPulseEvent`
`NtQueryEvent` `NtQueryIoCompletion` `NtQueryMutant` `NtQuerySemaphore` `NtQueryTimer` `NtQueueApcThread` `NtReleaseMutant` `NtReleaseSemaphore` `NtRemoveIoCompletion`
`NtResumeThread` `NtSetEvent` `NtSetIoCompletion` `NtSetSystemTime` `NtSetTimerEx` `NtSignalAndWaitForSingleObjectEx` `NtSuspendThread` `NtUserIoApcDispatcher`
`NtWaitForMultipleObjectsEx` `NtWaitForSingleObject` `NtWaitForSingleObjectEx` `NtYieldExecution`

`PsCreateSystemThread` `PsCreateSystemThreadEx` `PsQueryStatistics` `PsSetCreateThreadNotifyRoutine` `PsTerminateSystemThread`

### `mm`: memory (32; [README](mm/README.md))

`ExAllocatePool` `ExAllocatePoolWithTag` `ExFreePool` `ExQueryPoolBlockSize` `MmAllocateContiguousMemory` `MmAllocateContiguousMemoryEx` `MmAllocateSystemMemory`
`MmClaimGpuInstanceMemory` `MmCreateKernelStack` `MmDbgAllocateMemory` `MmDbgFreeMemory` `MmDbgQueryAvailablePages` `MmDbgReleaseAddress` `MmDbgWriteCheck`
`MmDeleteKernelStack` `MmFreeContiguousMemory` `MmFreeSystemMemory` `MmGetPhysicalAddress` `MmIsAddressValid` `MmLockUnlockBufferPages` `MmLockUnlockPhysicalPage`
`MmMapIoSpace` `MmPersistContiguousMemory` `MmQueryAddressProtect` `MmQueryAllocationSize` `MmQueryStatistics` `MmSetAddressProtect` `MmUnmapIoSpace`
`NtAllocateVirtualMemory` `NtFreeVirtualMemory` `NtProtectVirtualMemory` `NtQueryVirtualMemory`

### `io`, `ob`: files, devices, names (44 and 19; [README of `io`](io/README.md), [of `ob`](ob/README.md))

`FscGetCacheSize` `FscInvalidateIdleBlocks` `FscSetCacheSize` `IoAllocateIrp` `IoBuildAsynchronousFsdRequest` `IoBuildDeviceIoControlRequest`
`IoBuildSynchronousFsdRequest` `IoCheckShareAccess` `IoCreateDevice` `IoCreateFile` `IoDeleteDevice` `IoDismountVolume` `IoDismountVolumeByName` `IofCallDriver`
`IofCompleteRequest` `IoFreeIrp` `IoInitializeIrp` `IoInvalidDeviceRequest` `IoMarkIrpMustComplete` `IoQueryFileInformation` `IoQueryVolumeInformation` `IoQueueThreadIrp`
`IoRemoveShareAccess` `IoSetShareAccess` `IoStartNextPacket` `IoStartNextPacketByKey` `IoStartPacket` `IoSynchronousDeviceIoControlRequest` `IoSynchronousFsdRequest`
`NtCreateFile` `NtDeleteFile` `NtDeviceIoControlFile` `NtFlushBuffersFile` `NtFsControlFile` `NtOpenFile` `NtQueryDirectoryFile` `NtQueryFullAttributesFile`
`NtQueryInformationFile` `NtQueryVolumeInformationFile` `NtReadFile` `NtReadFileScatter` `NtSetInformationFile` `NtWriteFile` `NtWriteFileGather`

`IoCreateSymbolicLink` `IoDeleteSymbolicLink` `NtClose` `NtCreateDirectoryObject` `NtDuplicateObject` `NtOpenDirectoryObject` `NtOpenSymbolicLinkObject`
`NtQueryDirectoryObject` `NtQuerySymbolicLinkObject` `ObCreateObject` `ObfDereferenceObject` `ObfReferenceObject` `ObInsertObject` `ObMakeTemporaryObject`
`ObOpenObjectByName` `ObOpenObjectByPointer` `ObReferenceObjectByHandle` `ObReferenceObjectByName` `ObReferenceObjectByPointer`

### `rtl`, `xc`: the library, the ciphers (57 and 17; [README of `rtl`](rtl/README.md), [of `xc`](xc/README.md))

`RtlAnsiStringToUnicodeString` `RtlAppendStringToString` `RtlAppendUnicodeStringToString` `RtlAppendUnicodeToString` `RtlCharToInteger` `RtlCompareMemory`
`RtlCompareMemoryUlong` `RtlCompareString` `RtlCompareUnicodeString` `RtlCopyString` `RtlCopyUnicodeString` `RtlCreateUnicodeString` `RtlDowncaseUnicodeChar`
`RtlDowncaseUnicodeString` `RtlEnterCriticalSection` `RtlEnterCriticalSectionAndRegion` `RtlEqualString` `RtlEqualUnicodeString` `RtlExtendedIntegerMultiply`
`RtlExtendedLargeIntegerDivide` `RtlExtendedMagicDivide` `RtlFillMemory` `RtlFillMemoryUlong` `RtlFreeAnsiString` `RtlFreeUnicodeString` `RtlInitAnsiString`
`RtlInitializeCriticalSection` `RtlInitUnicodeString` `RtlIntegerToChar` `RtlIntegerToUnicodeString` `RtlLeaveCriticalSection` `RtlLeaveCriticalSectionAndRegion`
`RtlLowerChar` `RtlMapGenericMask` `RtlMoveMemory` `RtlMultiByteToUnicodeN` `RtlMultiByteToUnicodeSize` `RtlNtStatusToDosError` `RtlSnprintf` `RtlSprintf`
`RtlTimeFieldsToTime` `RtlTimeToTimeFields` `RtlTryEnterCriticalSection` `RtlUlongByteSwap` `RtlUnicodeStringToAnsiString` `RtlUnicodeStringToInteger`
`RtlUnicodeToMultiByteN` `RtlUnicodeToMultiByteSize` `RtlUpcaseUnicodeChar` `RtlUpcaseUnicodeString` `RtlUpcaseUnicodeToMultiByteN` `RtlUpperChar` `RtlUpperString`
`RtlUshortByteSwap` `RtlVsnprintf` `RtlVsprintf` `RtlZeroMemory`

`XcBlockCrypt` `XcBlockCryptCBC` `XcCryptService` `XcDESKeyParity` `XcHMAC` `XcKeyTable` `XcModExp` `XcPKDecPrivate` `XcPKEncPublic` `XcPKGetKeyLen` `XcRC4Crypt`
`XcRC4Key` `XcSHAFinal` `XcSHAInit` `XcSHAUpdate` `XcUpdateCrypto` `XcVerifyPKCS1Signature`

## The settings memory

| Number | Setting | From |
|---|---|---|
| `0` to `6` | time zone: minutes from UTC; names and dates of summer time | `time_zone_minutes`; the rest zeros, so there is no summer time |
| `7` `8` `9` | language, picture, sound | `language` `video` `audio` |
| `A` `B` `C` | parental control: games, password, films | zeros: nothing is locked |
| `D` to `10` | addresses for the network | zeros: automatic |
| `11` `12` | various switches, region of DVD films | zero; by `game_region` |
| `FF` | all of the above, 96 bytes with their checksum | |
| `100` `101` `102` | serial number, network address, key for the online service | `serial` `ethernet_address`, zeros |
| `103` `104` | region of the picture, region of titles | `av_region` `game_region` |
| `FFFE` `FFFF` | the part that a console encrypts, 48 bytes; everything, 256 bytes | not encrypted, and the zeros in front say so as on a development kit |

An unknown number is `C0000034`, too little room `C0000023` with the length, too much to save `C000000D`. Numbers `100` to `1FF` and `FFFE` cannot be saved.

What a title saves is in `settings.txt` in the hard disk's folder and holds in later runs as long as the host program says the same as when it was saved. A host program whose owner
chooses another language has the last word.

## More than one executable

`XLaunchNewImage` ends the run: `on_launch_data` gets the page that the title leaves, `on_exit` reason 2 and the path. The host program finds the file with `next_title`, makes a new
`Bridge` and a new `System` with `launch_data` and `executable` set, and loads the recompiled code of that executable into it. One bridge for each, because both executables lie at
`0x10000` and each has its own table of functions. The head of `launch.hpp` has the loop.

## Where it differs from the console

- **Time.** The variables move when the title reaches a safe point (a backward branch, a kernel function that waits). A title that stops the host for long finds them right afterwards, in
  one step. The functions that tell the time are up to a millisecond ahead of the variables.
- **A title whose threads all wait for each other** hangs a console. On a stepped clock (tests) the run ends with a message after half an hour of the console's time in which nobody asks
  for a time.
- **`HalReturnToFirmware`** and its kin end the run; the memory a title asked to keep does not live on in the next one.
- **Interrupt lines** count while they are asserted, whatever mode the title names.
- **`DbgBreakPoint`**: the handler sees the address behind the call, not the one of an instruction inside the kernel. One that adds 1 to it to get past the breakpoint sends the title to
  a place where no function begins, and it stops there.
- **The settings memory over the two-wire bus** is the same as the kernel's copy; on a console a program that writes the chip sees it in `ExQueryNonVolatileSetting` after a restart.
- **A display mode** makes a blanked picture visible again.
- **`ExReadWriteRefurbInfo`** counts runs whose title asks, not every start.

Not verified against a console: which reasons of `HalReturnToFirmware` run the shutdown routines (here all but 0 and 4), the number for the encoder's chip (option 16: 0), whether
`HalDiskModelNumber` is a string (nxdk) or a pointer to one (Cxbx-Reloaded, nboxkrnl), the revisions in configuration space of the slow devices.

## Tests

On a clock that gives the same run every time, through the address in the import table and with the convention of the table.

| Test | |
|---|---|
| `core_exports` | each of the 371 exports is there and has one owner; memory behind each of the 34 variables |
| `core_time` | the clocks against each other after a second of sleep and of computing, with interrupts held back, on the host's clock; the end of a run whose threads all wait |
| `core_variables` | contents of the variables, with and without a host program that sets them |
| `core_interlocked` `core_locks` | integers and lists; the lock's counters, and who gets in when, with threads that wait |
| `core_debug` | print, prompt, symbols, breakpoints with a handler that takes, one that continues, and none |
| `core_display` | 21 mode words, what the host program and the chip hear, every option, the filters |
| `core_executable` | sections on an executable the test makes |
| `core_launch` | every way out, the order of the routines, two executables with a page between them, twenty paths |
| `settings` `settings_file` | every number, blocks and checksums, saving; three runs over one folder, damaged files |
| `hal_bus` `hal_interrupts` | every register, device and port; a masked line that rings; DPCs |
| `objects` `waits` | the object manager and the printf; what a wait takes from each type of object |
| `seh*` | [exceptions](seh/README.md) |
| `waits_*` `timers*` `threads_*` | [`ke`](ke/README.md) and [`ps`](ps/README.md) |
| `memory_*` | [`mm`](mm/README.md) |
| `files_*` `drives*` `names` | [`io`](io/README.md) and [`ob`](ob/README.md) |
| `rtl_*` `crypto_*` | [`rtl`](rtl/README.md) and [`xc`](xc/README.md) |

`nue_test_legacy_xbox_title_*` (`tests/legacy/xbox/title/`): whole titles made by the test.
