// The functions of libkernel that this folder has, by their real names and with the console's types; exports.cpp puts them into the tables. What they check, in which order and
// with which error is the console's; README.md has the list, and where it is not.
#pragma once
#include "memory/types.hpp"
#include "nue_legacy/ps4/bridge/errors.hpp"

#include <cstdint>

namespace nue::legacy::ps4::system::memory {

// ---- direct memory: direct.cpp
uint64_t sceKernelGetDirectMemorySize();
int32_t sceKernelAllocateDirectMemory(int64_t from, int64_t to, uint64_t bytes, uint64_t alignment, int32_t memory_type, int64_t* out);
int32_t sceKernelAllocateMainDirectMemory(uint64_t bytes, uint64_t alignment, int32_t memory_type, int64_t* out);
int32_t sceKernelReleaseDirectMemory(int64_t start, uint64_t bytes);
int32_t sceKernelCheckedReleaseDirectMemory(int64_t start, uint64_t bytes);
int32_t sceKernelAvailableDirectMemorySize(int64_t from, int64_t to, uint64_t alignment, int64_t* out_start, uint64_t* out_bytes);
int32_t sceKernelDirectMemoryQuery(int64_t offset, int32_t flags, DirectQueryInfo* info, uint64_t info_bytes);
int32_t sceKernelGetDirectMemoryType(int64_t offset, int32_t* memory_type, int64_t* start, int64_t* end);
int32_t sceKernelSetDirectMemoryType(int64_t offset, uint64_t bytes, int32_t memory_type);
int32_t sceKernelMapDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment);
int32_t sceKernelMapNamedDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name);
int32_t sceKernelMapDirectMemory2(uint64_t* address, uint64_t bytes, int32_t memory_type, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment);
int32_t sceKernelInternalMapDirectMemory(int32_t pool, uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment);
int32_t sceKernelInternalMapNamedDirectMemory(int32_t pool, uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name);
int32_t pre250_sceKernelMapDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment);
int32_t pre250_sceKernelMapNamedDirectMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, int64_t physical, uint64_t alignment, const char* name);
int32_t sceKernelEnableDmemAliasing();
int32_t sceKernelEnableDmemAliasing2();

// ---- flexible memory and plain address space: flexible.cpp
int32_t sceKernelMapFlexibleMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags);
int32_t sceKernelMapNamedFlexibleMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, const char* name);
int32_t sceKernelMapNamedSystemFlexibleMemory(uint64_t* address, uint64_t bytes, int32_t protection, int32_t flags, const char* name);
int32_t sceKernelReleaseFlexibleMemory(uint64_t address, uint64_t bytes);
int32_t sceKernelAvailableFlexibleMemorySize(uint64_t* out);
int32_t sceKernelConfiguredFlexibleMemorySize(uint64_t* out);
int32_t sceKernelReserveVirtualRange(uint64_t* address, uint64_t bytes, int32_t flags, uint64_t alignment);
int32_t sceKernelSetPrtAperture(int32_t id, uint64_t address, uint64_t bytes);
int32_t sceKernelGetPrtAperture(int32_t id, uint64_t* address, uint64_t* bytes);

// ---- questions, names: queries.cpp
int32_t sceKernelVirtualQuery(uint64_t address, int32_t flags, VirtualQueryInfo* info, uint64_t info_bytes);
int32_t sceKernelQueryMemoryProtection(uint64_t address, uint64_t* start, uint64_t* end, uint32_t* protection);
int32_t sceKernelIsStack(uint64_t address, uint64_t* start, uint64_t* end);
int32_t sceKernelSetVirtualRangeName(uint64_t address, uint64_t bytes, const char* name);
int32_t sceKernelClearVirtualRangeName(uint64_t address, uint64_t bytes);
int32_t sceKernelGetPageTableStats(int32_t* cpu_total, int32_t* cpu_available, int32_t* gpu_total, int32_t* gpu_available);

// ---- the POSIX calls and what goes with them: mmap.cpp. Those without a name of the console's own are given with their POSIX names, which set errno
int32_t sceKernelMmap(uint64_t address, uint64_t bytes, int32_t protection, int32_t flags, int32_t descriptor, int64_t offset, uint64_t* out);
int32_t sceKernelMunmap(uint64_t address, uint64_t bytes);
int32_t sceKernelMprotect(uint64_t address, uint64_t bytes, int32_t protection);
int32_t sceKernelMtypeprotect(uint64_t address, uint64_t bytes, int32_t memory_type, int32_t protection);
int32_t sceKernelMsync(uint64_t address, uint64_t bytes, int32_t flags);
int32_t sceKernelMlock(uint64_t address, uint64_t bytes);
int32_t sceKernelMunlock(uint64_t address, uint64_t bytes);
int32_t sceKernelMlockall(int32_t flags);
int32_t sceKernelMunlockall();
uint64_t mmap(uint64_t address, uint64_t bytes, int32_t protection, int32_t flags, int32_t descriptor, int64_t offset);
int32_t munmap(uint64_t address, uint64_t bytes);
int32_t mprotect(uint64_t address, uint64_t bytes, int32_t protection);
int32_t madvise(uint64_t address, uint64_t bytes, int32_t advice);
int32_t msync(uint64_t address, uint64_t bytes, int32_t flags);
int32_t mlock(uint64_t address, uint64_t bytes);
int32_t munlock(uint64_t address, uint64_t bytes);
int32_t mlockall(int32_t flags);
int32_t munlockall();
int32_t getpagesize();

// ---- several at once: batch.cpp
int32_t sceKernelBatchMap(BatchEntry* entries, int32_t count, int32_t* done);
int32_t sceKernelBatchMap2(BatchEntry* entries, int32_t count, int32_t* done, int32_t flags);

// ---- memory pools: pool.cpp
int32_t sceKernelMemoryPoolExpand(int64_t from, int64_t to, uint64_t bytes, uint64_t alignment, int64_t* out);
int32_t sceKernelMemoryPoolReserve(uint64_t address, uint64_t bytes, uint64_t alignment, int32_t flags, uint64_t* out);
int32_t sceKernelMemoryPoolCommit(uint64_t address, uint64_t bytes, int32_t memory_type, int32_t protection, int32_t flags);
int32_t sceKernelMemoryPoolDecommit(uint64_t address, uint64_t bytes, int32_t flags);
int32_t sceKernelMemoryPoolMove(uint64_t to, uint64_t from, uint64_t bytes, int32_t flags);
int32_t sceKernelMemoryPoolBatch(const PoolBatchEntry* entries, int32_t count, int32_t* done, int32_t flags);
int32_t sceKernelMemoryPoolGetBlockStats(PoolBlockStats* out, uint64_t out_bytes);

// ---- among themselves
constexpr int32_t answer(int32_t errno_number) { return errno_number ? kernel_error(errno_number) : 0; }
int32_t check_name(const char* name);                                   // an errno: EFAULT for none, ENAMETOOLONG
// The range of a title's (address, bytes): from the page it begins in to the end of the page it ends in. False: it wraps around.
bool pages_of(uint64_t address, uint64_t bytes, uint64_t& first, uint64_t& end);
// A fixed address of 0: an error since 1.70, and before that no fixed address at all. An errno; may take kMapFixed out of `flags`.
int32_t check_fixed(uint64_t address, uint32_t& flags);
int32_t check_end(uint64_t address, uint64_t bytes);                    // of a fixed address: an errno when it is not among the title's addresses
bool good_alignment(uint64_t alignment);                                // 0, or a power of two from 16 KiB to 1 GiB
int32_t map_flexible_as(uint64_t* address, uint64_t bytes, uint32_t protection, uint32_t flags, uint64_t alignment, const char* name, uint8_t traits);     // an errno
void adopt_images();                                                    // the title's images into the books, once each. Without the lock of the books
void write_views(uint64_t first, uint64_t end);                         // shared views of files between them, back into their files
void close_views();                                                     // of files that no page shows any more
void views_may_change(uint64_t first, uint64_t end);                    // the title may write into those between them from now on
// Before a mapping at a fixed address, and without the lock: it may go over an image that the books do not know yet, or over a view of a file.
inline void make_way(uint32_t flags, uint64_t address, uint64_t bytes) {
    if (!(flags & kMapFixed)) return;
    adopt_images();
    if (!(flags & kMapNoOverwrite)) write_views(address, address + bytes);
}

}  // namespace nue::legacy::ps4::system::memory
