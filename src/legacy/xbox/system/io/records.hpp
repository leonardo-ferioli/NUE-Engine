// The records and numbers of files, volumes, devices and their requests, as a title has them in its memory. Layouts from nxdk's xboxkrnl.h (CC0-1.0).
#pragma once
#include "nue_legacy/xbox/kernel_types.hpp"

#include <cstddef>
#include <cstdint>

namespace nue::legacy::xbox::system::io {

inline constexpr NtStatus
    kStatusBufferOverflow = NtStatus(0x80000005), kStatusAccessViolation = NtStatus(0xC0000005), kStatusMoreProcessingRequired = NtStatus(0xC0000016),
    kStatusDeletePending = NtStatus(0xC0000056), kStatusNotSameDevice = NtStatus(0xC00000D4), kStatusMediaWriteProtected = NtStatus(0xC00000A2), kStatusFileClosed = NtStatus(0xC0000128),
    kStatusUnrecognizedVolume = NtStatus(0xC000014F), kStatusVolumeDismounted = NtStatus(0xC000026E);

// What a file is opened for
enum : uint32_t {
    kReadData = 0x1, kWriteData = 0x2, kAppendData = 0x4, kReadEa = 0x8, kWriteEa = 0x10, kExecute = 0x20, kDeleteChild = 0x40, kReadAttributes = 0x80, kWriteAttributes = 0x100,
    kDelete = 0x10000, kReadControl = 0x20000, kSynchronize = 0x100000, kGenericAll = 0x10000000, kGenericExecute = 0x20000000, kGenericWrite = 0x40000000, kGenericRead = 0x80000000,
    kAllFileAccess = 0x1F01FF,
};
enum : uint32_t { kShareRead = 1, kShareWrite = 2, kShareDelete = 4, kShareAll = 7 };
enum : uint32_t { kSupersede = 0, kOpen = 1, kCreate = 2, kOpenIf = 3, kOverwrite = 4, kOverwriteIf = 5 };
enum : uint32_t { kSuperseded = 0, kOpened = 1, kCreated = 2, kOverwritten = 3, kExists = 4, kDoesNotExist = 5 };         // IO_STATUS_BLOCK.Information of an open
enum : uint32_t {                                                   // create options
    kDirectoryFile = 0x1, kWriteThrough = 0x2, kSequentialOnly = 0x4, kNoBuffering = 0x8, kSynchronousAlert = 0x10, kSynchronousNonalert = 0x20, kNonDirectoryFile = 0x40,
    kDeleteOnClose = 0x1000, kOpenByFileId = 0x2000, kOpenForBackup = 0x4000, kFreeSpaceQuery = 0x800000, kAllOptions = 0xFFFFFF,
};
enum : uint32_t { kOpenTargetDirectory = 0x4, kCheckParameters = 0x200 };                  // the last argument of IoCreateFile
enum : uint32_t { kReadOnly = 0x1, kHidden = 0x2, kSystem = 0x4, kDirectory = 0x10, kArchive = 0x20, kNormal = 0x80, kKeptAttributes = 0x27, kAllAttributes = 0x7FFF };
enum : uint8_t { kDeletePendingBit = 0x01, kReadBit = 0x02, kWriteBit = 0x04, kDeleteBit = 0x08, kSharedReadBit = 0x10, kSharedWriteBit = 0x20, kSharedDeleteBit = 0x40, kSynchronizeBit = 0x80 };  // FileObject::Access
enum : uint8_t { kUnbuffered = 0x01, kSynchronousFile = 0x02, kAlertableFile = 0x04, kSequentialFile = 0x08, kCleanedUp = 0x10, kHandleCreated = 0x20, kAppendOnly = 0x80 };                      // FileObject::Flags

struct ShareAccess { uint8_t OpenCount, Readers, Writers, Deleters, SharedRead, SharedWrite, SharedDelete; };
struct CompletionContext { uint32_t Port, Key; };                   // FileObject::CompletionContext points to one

// ---- FILE_INFORMATION_CLASS, and the records that belong to them
enum : uint32_t {
    kFileDirectory = 1, kFileFullDirectory = 2, kFileBothDirectory = 3, kFileBasic = 4, kFileStandard = 5, kFileInternal = 6, kFileEa = 7, kFileAccess = 8, kFileName = 9, kFileRename = 10,
    kFileLink = 11, kFileNames = 12, kFileDisposition = 13, kFilePosition = 14, kFileFullEa = 15, kFileMode = 16, kFileAlignment = 17, kFileAll = 18, kFileAllocation = 19, kFileEndOfFile = 20,
    kFileAlternateName = 21, kFileStream = 22, kFileCompletion = 30, kFileNetworkOpen = 34, kFileAttributeTag = 35, kFileClasses = 37,
};
struct BasicInformation { int64_t CreationTime, LastAccessTime, LastWriteTime, ChangeTime; uint32_t FileAttributes, Padding; };
struct StandardInformation { int64_t AllocationSize, EndOfFile; uint32_t NumberOfLinks; uint8_t DeletePending, Directory, Padding[2]; };
struct NetworkOpenInformation { int64_t CreationTime, LastAccessTime, LastWriteTime, ChangeTime, AllocationSize, EndOfFile; uint32_t FileAttributes, Padding; };
struct NameInformation { uint32_t Length; char Name[4]; };
struct RenameInformation { uint8_t ReplaceIfExists, Padding[3]; uint32_t RootDirectory; AnsiString FileName; };
struct CompletionInformation { uint32_t Port, Key; };
struct AllInformation { BasicInformation Basic; StandardInformation Standard; int64_t IndexNumber; uint32_t EaSize, AccessFlags; int64_t Position; uint32_t Mode, Alignment; NameInformation Name; };
struct DirectoryInformation { uint32_t NextEntryOffset, FileIndex; int64_t CreationTime, LastAccessTime, LastWriteTime, ChangeTime, EndOfFile, AllocationSize; uint32_t FileAttributes, FileNameLength; };
struct NamesInformation { uint32_t NextEntryOffset, FileIndex, FileNameLength; };

// ---- FS_INFORMATION_CLASS
enum : uint32_t { kVolume = 1, kVolumeLabel = 2, kVolumeSize = 3, kVolumeDevice = 4, kVolumeAttribute = 5, kVolumeControl = 6, kVolumeFullSize = 7, kVolumeObjectId = 8, kVolumeClasses = 9 };
struct VolumeInformation { int64_t CreationTime; uint32_t SerialNumber, LabelLength; uint8_t SupportsObjects; char Label[7]; };
struct SizeInformation { int64_t TotalAllocationUnits, AvailableAllocationUnits; uint32_t SectorsPerAllocationUnit, BytesPerSector; };
struct DeviceInformation { uint32_t DeviceType, Characteristics; };
struct AttributeInformation { uint32_t Attributes; int32_t MaximumNameLength; uint32_t NameLength; char Name[4]; };

// ---- control codes
enum : uint32_t {
    kDiskGetGeometry = 0x70000, kDiskGetPartition = 0x74004, kDiskVerify = 0x70014, kDiskCheckVerify = 0x74800, kCdromCheckVerify = 0x24800, kCdromGetGeometry = 0x2404C, kScsiDirect = 0x4D014,
    kDismountVolume = 0x90020,
};
struct Geometry { int64_t Cylinders; uint32_t MediaType, TracksPerCylinder, SectorsPerTrack, BytesPerSector; };
struct PartitionInformation { int64_t StartingOffset, PartitionLength; uint32_t HiddenSectors, PartitionNumber; uint8_t PartitionType, BootIndicator, RecognizedPartition, RewritePartition, Padding[4]; };
struct ScsiPassThrough { uint16_t Length; uint8_t Status, Path, Target, Lun, CdbLength, SenseLength, DataIn, Padding[3]; uint32_t DataLength, Timeout, DataBuffer, SenseOffset; uint8_t Cdb[16]; };

// ---- drivers, devices and their requests
enum : int16_t { kIoDevice = 3, kIoDriver = 4, kIoFile = 5, kIoIrp = 6 };
enum : uint8_t { kDeviceCdRom = 2, kDeviceCdRomFiles = 3, kDeviceDisk = 7, kDeviceDiskFiles = 8, kDeviceMemoryUnit = 0x3A, kDeviceMediaBoard = 0x3B };
enum : uint32_t { kRawMountOnly = 0x1, kExclusive = 0x2, kDirectIo = 0x4, kHasName = 0x8, kInitializing = 0x10 };           // DeviceObject::Flags
inline constexpr unsigned kMajorFunctions = 14;
enum : uint8_t { kMajorCreate = 0, kMajorClose = 1, kMajorRead = 2, kMajorWrite = 3, kMajorFlush = 6, kMajorDeviceControl = 10, kMajorInternalControl = 11, kMajorShutdown = 12, kMajorCleanup = 13 };
struct DriverObject { uint32_t StartIo, DeleteDevice, DismountVolume, MajorFunction[kMajorFunctions]; };
struct DeviceQueue { int16_t Type; uint8_t Size, Busy; ListEntry List; };
struct DeviceObject {
    int16_t Type; uint16_t Size; int32_t ReferenceCount;
    uint32_t DriverObject, MountedOrSelfDevice, CurrentIrp, Flags, DeviceExtension;
    uint8_t DeviceType, StartIoFlags; int8_t StackSize; uint8_t DeletePending;
    uint32_t SectorSize, AlignmentRequirement;
    io::DeviceQueue DeviceQueue;
    KEvent DeviceLock;
    uint32_t StartIoKey;
};
// The union behind UserEvent holds a routine and its context for reads and writes, and a 64-bit AllocationSize for creations; the one of the tail also a KAPC.
struct Irp {
    int16_t Type; uint16_t Size; uint32_t Flags;
    ListEntry ThreadListEntry;
    IoStatusBlock IoStatus;
    int8_t StackCount, CurrentLocation; uint8_t PendingReturned, Cancel;
    uint32_t UserIosb, UserEvent, Padding, UserApcRoutine, UserApcContext, UserBuffer, SegmentArray, LockedBufferLength;
    uint32_t Tail[5];                                               // a device queue's entry, or five words for the driver
    uint32_t Thread; ListEntry Entry; uint32_t CurrentStackLocation, OriginalFileObject, Padding2;
};
struct StackLocation { uint8_t MajorFunction, MinorFunction, Flags, Control; uint32_t Padding, Parameters[4], DeviceObject, FileObject, CompletionRoutine, Context; };
enum : uint32_t {                                                   // Irp::Flags
    kIrpNoCache = 0x1, kIrpMountCompletion = 0x2, kIrpSynchronous = 0x4, kIrpCreate = 0x8, kIrpRead = 0x10, kIrpWrite = 0x20, kIrpClose = 0x40, kIrpDeferCompletion = 0x80, kIrpNoCancel = 0x1000,
};
enum : uint8_t { kLocationPending = 0x01, kLocationMustComplete = 0x02, kOnCancel = 0x20, kOnSuccess = 0x40, kOnError = 0x80 };        // StackLocation::Control

static_assert(sizeof(BasicInformation) == 40 && sizeof(StandardInformation) == 24 && sizeof(NetworkOpenInformation) == 56 && sizeof(RenameInformation) == 16);
static_assert(sizeof(AllInformation) == 104 && offsetof(AllInformation, Position) == 80 && sizeof(DirectoryInformation) == 64 && sizeof(NamesInformation) == 12);
static_assert(sizeof(VolumeInformation) == 24 && offsetof(VolumeInformation, Label) == 17 && sizeof(SizeInformation) == 24 && sizeof(AttributeInformation) == 16);
static_assert(sizeof(Geometry) == 24 && sizeof(PartitionInformation) == 32 && offsetof(ScsiPassThrough, DataBuffer) == 20 && sizeof(ScsiPassThrough) == 44);
static_assert(sizeof(DriverObject) == 68 && sizeof(DeviceObject) == 72 && offsetof(DeviceObject, DeviceQueue) == 0x28 && offsetof(DeviceObject, DeviceLock) == 0x34);
static_assert(sizeof(Irp) == 0x68 && offsetof(Irp, UserIosb) == 0x1C && offsetof(Irp, UserApcRoutine) == 0x28 && offsetof(Irp, Tail) == 0x3C && offsetof(Irp, CurrentStackLocation) == 0x5C);
static_assert(sizeof(StackLocation) == 40 && offsetof(StackLocation, DeviceObject) == 0x18);

}  // namespace nue::legacy::xbox::system::io
