// Memory pools: a store of physical blocks of 64 KiB, and address ranges where the title puts them in and takes them out without choosing which.
#include "memory/books.hpp"
#include "memory/functions.hpp"
#include "memory/limits.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps4::system::memory {
namespace {

// The console keeps two bits for a block's type and tells one of three.
int32_t kept_type(int32_t type) { return type == kWriteBackOnion || type == kWriteCombineGarlic ? type : kWriteBackGarlic; }
uint32_t kept_protection(int32_t protection) {
    const uint32_t p = static_cast<uint32_t>(protection) & (kReads | kWrites);
    return p & kCpuWrite ? p | kCpuRead : p;
}

}  // namespace

int32_t sceKernelMemoryPoolExpand(int64_t from, int64_t to, uint64_t bytes, uint64_t alignment, int64_t* out) {
    if (!out) return kernel_error(kEFAULT);
    if (from < 0 || to < 0 || (alignment && (!power_of_two(alignment) || alignment < kBlock)) || !whole(bytes, kBlock)) return kernel_error(kEINVAL);
    if (!bytes) { *out = from; return 0; }
    const uint64_t end = std::min(uint64_t(to), limits().direct);
    if (uint64_t(from) >= end) return kernel_error(kENOMEM);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    const uint64_t at = b.direct.allocate(uint64_t(from), end, bytes, std::max(alignment, kBlock), kWriteCombineGarlic);
    if (at == kNowhere) return kernel_error(kENOMEM);
    b.blocks.add(at, bytes);
    *out = static_cast<int64_t>(at);
    return 0;
}

int32_t sceKernelMemoryPoolReserve(uint64_t address, uint64_t bytes, uint64_t alignment, int32_t flags, uint64_t* out) {
    constexpr uint64_t kSystemFirst = 0x7F0000000ull, kSystemEnd = 0xFF0000000ull;                // no pool at a fixed address may touch these
    const uint32_t f = static_cast<uint32_t>(flags);
    if (!out) return kernel_error(kEFAULT);
    if ((f & ~uint32_t(kMapFixed | kMapNoOverwrite)) || (alignment && (!power_of_two(alignment) || alignment < kPoolUnit || alignment > (1ull << 31))) || !bytes || !whole(bytes, kPoolUnit) ||
        bytes > kGpuAddressLimit)
        return kernel_error(kEINVAL);
    if (f & kMapFixed) {
        if (!address || !whole(address, kPoolUnit)) return kernel_error(kEINVAL);
        if (const int32_t error = check_end(address, bytes)) return kernel_error(error);
        if (address < kSystemEnd && address + bytes > kSystemFirst) return kernel_error(kEINVAL);
        make_way(f, address, bytes);
    }
    Request q{f & kMapFixed ? address : up(std::min(address, kGpuAddressLimit), kPage), bytes, 0, f, std::max(alignment, kPoolUnit), "anon"};
    Books& b = books();
    std::lock_guard lock(b.mutex);
    if (const int32_t error = map_pool(b, q)) return kernel_error(error);
    *out = q.address;
    return 0;
}

int32_t sceKernelMemoryPoolCommit(uint64_t address, uint64_t bytes, int32_t memory_type, int32_t protection, int32_t) {
    if (memory_type < 0 || memory_type > kLastType || bytes > ~0ull - address) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    return answer(commit_blocks(b, address, address + bytes, kept_type(memory_type), kept_protection(protection)));
}
int32_t sceKernelMemoryPoolDecommit(uint64_t address, uint64_t bytes, int32_t) {
    if (bytes > ~0ull - address) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    return answer(decommit_blocks(b, address, address + bytes));
}
int32_t sceKernelMemoryPoolMove(uint64_t to, uint64_t from, uint64_t bytes, int32_t) {
    if (bytes > ~0ull - to || bytes > ~0ull - from) return kernel_error(kEINVAL);
    Books& b = books();
    std::lock_guard lock(b.mutex);
    return answer(move_blocks(b, to, from, bytes));
}

int32_t sceKernelMemoryPoolBatch(const PoolBatchEntry* entries, int32_t count, int32_t* done, int32_t) {
    if (!entries) return kernel_error(kEINVAL);
    int32_t result = 0, i = 0;
    for (; i < count; ++i) {
        const PoolBatchEntry& e = entries[i];
        const int32_t flags = static_cast<int32_t>(e.flags);
        switch (e.operation) {
        case PoolOperation::Commit: result = sceKernelMemoryPoolCommit(e.range.address, e.range.bytes, e.range.memory_type, e.range.protection, flags); break;
        case PoolOperation::Decommit: result = sceKernelMemoryPoolDecommit(e.range.address, e.range.bytes, flags); break;
        case PoolOperation::Protect: result = sceKernelMprotect(e.range.address, e.range.bytes, e.range.protection); break;
        case PoolOperation::TypeProtect: result = sceKernelMtypeprotect(e.range.address, e.range.bytes, e.range.memory_type, e.range.protection); break;
        case PoolOperation::Move: result = sceKernelMemoryPoolMove(e.move.to, e.move.from, e.move.bytes, flags); break;
        default: result = kernel_error(kEINVAL);
        }
        if (result) break;
    }
    if (done) *done = i;
    return result;
}

int32_t sceKernelMemoryPoolGetBlockStats(PoolBlockStats* out, uint64_t out_bytes) {
    if (!out) return kernel_error(kEFAULT);
    PoolBlockStats s;
    {
        Books& b = books();
        std::lock_guard lock(b.mutex);
        s = b.blocks.stats();
    }
    std::memcpy(out, &s, static_cast<size_t>(std::min<uint64_t>(out_bytes, sizeof s)));
    return 0;
}

}  // namespace nue::legacy::ps4::system::memory
