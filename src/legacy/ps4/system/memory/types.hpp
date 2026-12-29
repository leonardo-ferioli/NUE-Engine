// The numbers of the console's memory functions, and the structures that a title reads. All sizes are bytes.
#pragma once
#include "nue_legacy/ps4/bridge/memory.hpp"

#include <cstddef>
#include <cstdint>

namespace nue::legacy::ps4::system::memory {

enum MapFlag : uint32_t {
    kMapShared = 0x1, kMapPrivate = 0x2, kMapFixed = 0x10, kMapNoOverwrite = 0x80, kMapVoid = 0x100, kMapStack = 0x400, kMapNoSync = 0x800, kMapAnon = 0x1000, kMapSystem = 0x2000,
    kMapSanitizer = 0x200000, kMapNoCoalesce = 0x400000,
    kMapAlignment = 0x1F000000,                                         // the alignment's logarithm
};
// Memory types. "Onion" and "garlic" are the two buses between the processors and the memory; here the type is only kept and told.
inline constexpr int32_t kTypeAsItIs = -1, kWriteBackOnion = 0, kWriteCombineGarlic = 3, kWriteBackGarlic = 10, kLastType = 10;
inline constexpr uint32_t kAllProtections = 0x37, kWrites = kCpuWrite | kGpuWrite, kReads = kCpuRead | kGpuRead;

inline constexpr uint64_t kMiB = 1ull << 20;
inline constexpr uint64_t kDirectEnd = 0x5000000000ull;                 // no offset of direct memory is as high as this, whatever the console has
inline constexpr uint64_t kFirstPlace = 0x200000000ull;                 // where the console looks for room when the title names no address
inline constexpr uint64_t kFirstSystemPlace = 0x880000000ull;           // the same for sceKernelMapNamedSystemFlexibleMemory
inline constexpr uint64_t kBlock = 64 << 10;                            // memory pools commit in these
inline constexpr uint64_t kPoolUnit = 2 * kMiB;                         // and are reserved in these
inline constexpr uint64_t kNowhere = ~0ull;
inline constexpr size_t kNameBytes = 32;                                // with the zero

constexpr uint64_t down(uint64_t v, uint64_t unit) { return v & ~(unit - 1); }                 // `unit`: a power of two
constexpr uint64_t up(uint64_t v, uint64_t unit) { return (v + unit - 1) & ~(unit - 1); }
constexpr bool whole(uint64_t v, uint64_t unit = kPage) { return (v & (unit - 1)) == 0; }
constexpr bool power_of_two(uint64_t v) { return v && (v & (v - 1)) == 0; }
constexpr unsigned long long ull(uint64_t v) { return v; }              // for printf

enum QueryBit : uint8_t { kIsFlexible = 1, kIsDirect = 2, kIsStack = 4, kIsPooled = 8, kIsCommitted = 16 };
struct VirtualQueryInfo {                                               // sceKernelVirtualQuery
    uint64_t start, end, offset;
    int32_t protection, memory_type;
    uint8_t bits;                                                       // QueryBit
    char name[kNameBytes];
};
static_assert(sizeof(VirtualQueryInfo) == 72 && offsetof(VirtualQueryInfo, name) == 0x21);
struct DirectQueryInfo { uint64_t start, end; int32_t memory_type; };   // sceKernelDirectMemoryQuery
static_assert(sizeof(DirectQueryInfo) == 24);

enum class BatchOperation : int32_t { MapDirect = 0, Unmap = 1, Protect = 2, MapFlexible = 3, TypeProtect = 4 };
struct BatchEntry {                                                     // sceKernelBatchMap
    uint64_t address, offset, bytes;
    uint8_t protection;
    int8_t memory_type;
    int16_t unused;
    BatchOperation operation;
};
static_assert(sizeof(BatchEntry) == 32);

enum class PoolOperation : uint32_t { Commit = 1, Decommit = 2, Protect = 3, TypeProtect = 4, Move = 5 };
struct PoolBatchEntry {                                                 // sceKernelMemoryPoolBatch
    PoolOperation operation;
    uint32_t flags;
    union {
        struct { uint64_t address, bytes; uint8_t protection, memory_type; } range;
        struct { uint64_t to, from, bytes; } move;
    };
};
static_assert(sizeof(PoolBatchEntry) == 32);
struct PoolBlockStats { int32_t available_flushed, available_cached, allocated_flushed, allocated_cached; };

}  // namespace nue::legacy::ps4::system::memory
