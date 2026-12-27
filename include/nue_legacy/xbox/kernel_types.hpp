// Structures of the kernel that the game sees in its memory, with the console's sizes: a pointer is a uint32_t. Layouts from nxdk's xboxkrnl.h (CC0-1.0); the thread
// block from public descriptions of the NT kernel. They are read and written in place: `Guest<KEVENT> event; event.in(ctx)->Header.SignalState = 1;`
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::xbox {

using NtStatus = int32_t;
enum : NtStatus {
    kStatusSuccess = 0, kStatusAbandonedWait = 0x80, kStatusUserApc = 0xC0, kStatusAlerted = 0x101, kStatusTimeout = 0x102, kStatusPending = 0x103,
    kStatusObjectNameExists = 0x40000000, kStatusNoMoreFiles = NtStatus(0x80000006),
    kStatusUnsuccessful = NtStatus(0xC0000001), kStatusNotImplemented = NtStatus(0xC0000002), kStatusInvalidInfoClass = NtStatus(0xC0000003), kStatusInfoLengthMismatch = NtStatus(0xC0000004),
    kStatusInvalidHandle = NtStatus(0xC0000008), kStatusInvalidParameter = NtStatus(0xC000000D), kStatusNoSuchDevice = NtStatus(0xC000000E), kStatusNoSuchFile = NtStatus(0xC000000F),
    kStatusEndOfFile = NtStatus(0xC0000011), kStatusNoMemory = NtStatus(0xC0000017), kStatusConflictingAddresses = NtStatus(0xC0000018), kStatusUnableToFreeVm = NtStatus(0xC000001A),
    kStatusAccessDenied = NtStatus(0xC0000022), kStatusBufferTooSmall = NtStatus(0xC0000023), kStatusObjectTypeMismatch = NtStatus(0xC0000024), kStatusObjectNameInvalid = NtStatus(0xC0000033),
    kStatusObjectNameNotFound = NtStatus(0xC0000034), kStatusObjectNameCollision = NtStatus(0xC0000035), kStatusObjectPathNotFound = NtStatus(0xC000003A),
    kStatusSharingViolation = NtStatus(0xC0000043), kStatusInvalidPageProtection = NtStatus(0xC0000045), kStatusMutantNotOwned = NtStatus(0xC0000046), kStatusSemaphoreLimit = NtStatus(0xC0000047),
    kStatusDiskFull = NtStatus(0xC000007F), kStatusFreeVmNotAtBase = NtStatus(0xC000009F), kStatusMemoryNotAllocated = NtStatus(0xC00000A0), kStatusFileIsADirectory = NtStatus(0xC00000BA),
    kStatusInvalidDeviceRequest = NtStatus(0xC0000010), kStatusObjectPathSyntaxBad = NtStatus(0xC000003B), kStatusSuspendCountExceeded = NtStatus(0xC000004A),
    kStatusThreadIsTerminating = NtStatus(0xC000004B), kStatusInvalidImageFormat = NtStatus(0xC000007B), kStatusInsufficientResources = NtStatus(0xC000009A),
    kStatusIoDeviceError = NtStatus(0xC0000185),
    kStatusNotADirectory = NtStatus(0xC0000103), kStatusDirectoryNotEmpty = NtStatus(0xC0000101), kStatusCannotDelete = NtStatus(0xC0000121), kStatusCancelled = NtStatus(0xC0000120),
};

struct ListEntry { uint32_t Flink, Blink; };
struct AnsiString { uint16_t Length, MaximumLength; uint32_t Buffer; };
struct UnicodeString { uint16_t Length, MaximumLength; uint32_t Buffer; };
struct ObjectAttributes { uint32_t RootDirectory; uint32_t ObjectName; uint32_t Attributes; };      // AnsiString*
struct IoStatusBlock { NtStatus Status; uint32_t Information; };
struct KSystemTime { uint32_t LowPart; int32_t High1Time, High2Time; };

enum DispatcherType : uint8_t { kNotificationEvent = 0, kSynchronizationEvent = 1, kMutantObject = 2, kQueueObject = 4, kSemaphoreObject = 5, kThreadObject = 6,
                                kNotificationTimer = 8, kSynchronizationTimer = 9 };
struct DispatcherHeader { uint8_t Type, Absolute, Size, Inserted; int32_t SignalState; ListEntry WaitListHead; };    // Size in 32-bit words
struct KEvent { DispatcherHeader Header; };
struct KSemaphore { DispatcherHeader Header; int32_t Limit; };
struct KMutant { DispatcherHeader Header; ListEntry MutantListEntry; uint32_t OwnerThread; uint8_t Abandoned, Padding[3]; };
struct KTimer { DispatcherHeader Header; uint32_t DueTimeLow, DueTimeHigh; ListEntry TimerListEntry; uint32_t Dpc; int32_t Period; };
struct KDpc { int16_t Type; uint8_t Inserted, Padding; ListEntry DpcListEntry; uint32_t DeferredRoutine, DeferredContext, SystemArgument1, SystemArgument2; };
struct KApc { int16_t Type; int8_t ApcMode; uint8_t Inserted; uint32_t Thread; ListEntry ApcListEntry; uint32_t KernelRoutine, RundownRoutine, NormalRoutine, NormalContext, SystemArgument1, SystemArgument2; };
struct KQueue { DispatcherHeader Header; ListEntry EntryListHead; uint32_t CurrentCount, MaximumCount; ListEntry ThreadListHead; };
struct KWaitBlock { ListEntry WaitListEntry; uint32_t Thread, Object, NextWaitBlock; int16_t WaitKey, WaitType; };
struct KInterrupt { uint32_t ServiceRoutine, ServiceContext, BusInterruptLevel, Irql; uint8_t Connected, ShareVector, Mode, Padding; uint32_t ServiceCount, DispatchCode[22]; };
struct FileObject {                                                  // body of an object of type File: the title may hold a pointer to it, and waits on `Event`
    int16_t Type;
    uint8_t Access;                                                  // bits: 0 delete pending, 1 read, 2 write, 3 delete, 4 to 6 the same shared
    uint8_t Flags;
    uint32_t DeviceObject, FsContext, FsContext2;
    NtStatus FinalStatus;
    uint32_t Padding;
    int64_t CurrentByteOffset;
    uint32_t RelatedFileObject, CompletionContext;                   // CompletionContext: port and key (NtSetInformationFile), 0 without a port
    int32_t LockCount;
    KEvent Lock, Event;
    uint32_t Padding2;
};
struct RtlCriticalSection { DispatcherHeader Event; int32_t LockCount, RecursionCount; uint32_t OwningThread; };     // LockCount -1: free

struct KThread {
    DispatcherHeader Header;
    ListEntry MutantListHead;
    uint32_t KernelTime, StackBase, StackLimit, KernelStack, TlsData;
    uint8_t State, Alerted[2], Alertable, NpxState;
    int8_t Saturation, Priority;
    uint8_t Padding;
    struct { ListEntry ApcListHead[2]; uint32_t Process; uint8_t KernelApcInProgress, KernelApcPending, UserApcPending, ApcQueueable; } ApcState;
    uint32_t ContextSwitches;
    int32_t WaitStatus;
    uint8_t WaitIrql;
    int8_t WaitMode;
    uint8_t WaitNext, WaitReason;
    uint32_t WaitBlockList;
    ListEntry WaitListEntry;
    uint32_t WaitTime, KernelApcDisable;
    int32_t Quantum;
    int8_t BasePriority;
    uint8_t DecrementCount;
    int8_t PriorityDecrement;
    uint8_t DisableBoost, NpxIrql;
    int8_t SuspendCount;
    uint8_t Preempted, HasTerminated;
    uint32_t Queue;
    ListEntry QueueListEntry;
    uint32_t Align;
    KTimer Timer;
    KWaitBlock TimerWaitBlock;
    KApc SuspendApc;
    KSemaphore SuspendSemaphore;
    ListEntry ThreadListEntry;
    uint32_t Align2;
};
struct EThread {
    KThread Tcb;
    uint32_t CreateTime[2], ExitTime[2];
    NtStatus ExitStatus;
    ListEntry ReaperListEntry;
    uint32_t UniqueThread, StartAddress;
    ListEntry IrpList;
    uint32_t DebugData;
};

// The block fs points to: one processor, one block on the console. Here each guest thread has its own.
struct Kpcr {
    uint32_t ExceptionList;             // 0x00  0xFFFFFFFF: no frame
    uint32_t StackBase;                 // 0x04  top of the stack minus the floating-point save area: exactly the end of the thread's TLS bytes
    uint32_t StackLimit;                // 0x08
    uint32_t SubSystemTib, FiberData, ArbitraryUserPointer;
    uint32_t Self;                      // 0x18
    uint32_t SelfPcr;                   // 0x1C
    uint32_t Prcb;                      // 0x20  the address of CurrentThread
    uint8_t Irql, Padding[3];           // 0x24
    uint32_t CurrentThread;             // 0x28  KThread*
    uint32_t NextThread, IdleThread;
    uint32_t NpxThread, InterruptCount, DpcTime, InterruptTime, DebugDpcTime, KeContextSwitches, DpcInterruptRequested;     // 0x34
    ListEntry DpcListHead;              // 0x50
    uint32_t DpcRoutineActive;          // 0x58
    uint32_t DpcStack;                  // 0x5C
    uint32_t More[104];
};
inline constexpr uint32_t kFloatSaveArea = 528;                     // at the top of every thread's stack

static_assert(sizeof(KEvent) == 16 && sizeof(KSemaphore) == 20 && sizeof(KMutant) == 32 && sizeof(KTimer) == 40 && sizeof(KDpc) == 28 && sizeof(KApc) == 40 && sizeof(KQueue) == 40);
static_assert(offsetof(FileObject, CurrentByteOffset) == 0x18 && offsetof(FileObject, Event) == 0x3C && sizeof(FileObject) == 0x50);
static_assert(sizeof(KInterrupt) == 112 && sizeof(RtlCriticalSection) == 28 && sizeof(KWaitBlock) == 24 && sizeof(ObjectAttributes) == 12);
static_assert(offsetof(KThread, TlsData) == 0x28 && offsetof(KThread, Priority) == 0x32 && offsetof(KThread, ApcState) == 0x34 && offsetof(KThread, KernelApcDisable) == 0x68);
static_assert(offsetof(KThread, SuspendCount) == 0x75 && offsetof(KThread, Timer) == 0x88 && offsetof(KThread, ThreadListEntry) == 0x104 && sizeof(KThread) == 0x110);
static_assert(offsetof(EThread, ExitStatus) == 0x120 && offsetof(EThread, UniqueThread) == 0x12C && sizeof(EThread) == 0x140);
static_assert(offsetof(Kpcr, Prcb) == 0x20 && offsetof(Kpcr, Irql) == 0x24 && offsetof(Kpcr, CurrentThread) == 0x28 && offsetof(Kpcr, DpcRoutineActive) == 0x58);

}  // namespace nue::legacy::xbox
