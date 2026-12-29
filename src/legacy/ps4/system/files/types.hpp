// The numbers and structures of the console's file functions: FreeBSD 9's (sys/fcntl.h, sys/stat.h, sys/dirent.h, sys/poll.h), with the console's own
// asynchronous requests.
#pragma once
#include <cstddef>
#include <cstdint>

namespace nue::legacy::ps4::system::files {

struct Timespec { int64_t seconds, nanoseconds; };
struct Timeval { int64_t seconds, microseconds; };

// ---- struct stat
enum FileMode : uint32_t { kKindMask = 0xF000, kCharacterKind = 0x2000, kDirectoryKind = 0x4000, kRegularKind = 0x8000, kSocketKind = 0xC000 };
struct Stat {
    uint32_t device, inode;
    uint16_t mode, links;
    uint32_t user, group, special_device;
    Timespec accessed, modified, changed;
    int64_t size, blocks;                                               // blocks: of 512 bytes
    uint32_t block_size, flags, generation;
    int32_t spare;
    Timespec created;
};
static_assert(sizeof(Stat) == 120 && offsetof(Stat, mode) == 8 && offsetof(Stat, accessed) == 24);
static_assert(offsetof(Stat, size) == 72 && offsetof(Stat, block_size) == 88 && offsetof(Stat, created) == 104);

// ---- struct dirent: this, the name and a zero, up to the next multiple of 4 (or 8)
struct DirectoryRecord { uint32_t inode; uint16_t bytes; uint8_t type, name_length; };
static_assert(sizeof(DirectoryRecord) == 8);
enum RecordType : uint8_t { kRecordDevice = 2, kRecordDirectory = 4, kRecordFile = 8 };

// ---- open
enum OpenFlag : int32_t {
    kReadOnly = 0, kWriteOnly = 1, kReadWrite = 2, kAccessMask = 3,
    kNonBlock = 0x4, kAppend = 0x8, kSharedLock = 0x10, kExclusiveLock = 0x20, kSync = 0x80, kCreate = 0x200, kTruncate = 0x400, kExclusive = 0x800,
    kDataSync = 0x1000, kDirect = 0x10000, kDirectoryOnly = 0x20000, kCloseOnExec = 0x100000,
};
// F_GETFL does not tell these.
inline constexpr int32_t kOnlyOpening = kCreate | kTruncate | kExclusive | kDirectoryOnly | kCloseOnExec | kSharedLock | kExclusiveLock;
inline constexpr int32_t kWorkingDirectory = -100;                      // AT_FDCWD
inline constexpr int32_t kMaxPath = 1024, kMaxName = 255, kMaxPieces = 1024, kMaxDescriptors = 1024;

enum Whence : int32_t { kFromStart = 0, kFromHere = 1, kFromEnd = 2, kNextData = 3, kNextHole = 4 };
struct Iovec { void* base; uint64_t bytes; };

// ---- fcntl, flock, ioctl
enum ControlCommand : int32_t {
    kDuplicate = 0, kGetDescriptorFlags = 1, kSetDescriptorFlags = 2, kGetFlags = 3, kSetFlags = 4, kGetOwner = 5, kSetOwner = 6, kOldGetLock = 7,
    kOldSetLock = 8, kOldSetLockWait = 9,
    kDuplicateTo = 10, kGetLock = 11, kSetLock = 12, kSetLockWait = 13, kReadAhead = 15, kDarwinReadAhead = 16, kDuplicateCloseOnExec = 17,
    kDuplicateToCloseOnExec = 18,
};
struct RecordLock { int64_t start, length; int32_t process; int16_t type, whence; int32_t system; };
enum RecordLockType : int16_t { kReadLock = 1, kNoLock = 2, kWriteLock = 3 };
enum LockOperation : int32_t { kLockShared = 1, kLockExclusive = 2, kLockNonBlock = 4, kUnlock = 8 };
enum DeviceRequest : uint32_t {
    kSetCloseOnExec = 0x20006601, kClearCloseOnExec = 0x20006602, kSetNonBlock = 0x8004667E, kSetAsynchronous = 0x8004667D, kBytesToRead = 0x4004667F,
    kRandomBytes = 0x40445301, kRandomBytesToo = 0x40445302,            // of /dev/rng
};

// ---- access, poll, select
enum AccessMode : int32_t { kMayExecute = 1, kMayWrite = 2, kMayRead = 4 };
struct PollEntry { int32_t descriptor; int16_t wanted, happened; };
enum PollEvent : int32_t {
    kPollIn = 1, kPollUrgent = 2, kPollOut = 4, kPollError = 8, kPollHungUp = 0x10, kPollInvalid = 0x20,
    kPollInNormal = 0x40, kPollInBand = 0x80, kPollOutBand = 0x100,
};

// ---- struct statfs of FreeBSD 9
struct FileSystemStat {
    uint32_t version, type;
    uint64_t flags, block_size, transfer_size, blocks, free_blocks;
    int64_t available_blocks;
    uint64_t files;
    int64_t free_files;
    uint64_t sync_writes, async_writes, sync_reads, async_reads, spare[10];
    uint32_t name_max, owner;
    int32_t id[2];
    char spare_text[80], type_name[16], mounted_from[88], mounted_on[88];
};
static_assert(sizeof(FileSystemStat) == 472 && offsetof(FileSystemStat, name_max) == 184);
inline constexpr uint32_t kFileSystemStatVersion = 0x20030518;
enum MountFlag : uint64_t { kMountReadOnly = 1, kMountLocal = 0x1000 };

// ---- asynchronous requests
enum AioState : uint32_t { kAioSubmitted = 1, kAioProcessing = 2, kAioCompleted = 3, kAioAborted = 4 };
struct AioResult { int64_t value; uint32_t state; uint32_t padding; };  // value: how many bytes, or a kernel error
struct AioCommand { int64_t offset; int64_t bytes; void* buffer; AioResult* result; int32_t descriptor; int32_t padding; };
static_assert(sizeof(AioCommand) == 40 && sizeof(AioResult) == 16 && offsetof(AioCommand, descriptor) == 32);
enum AioWaitMode : uint32_t { kAioWaitAll = 1, kAioWaitAny = 2 };

}  // namespace nue::legacy::ps4::system::files
