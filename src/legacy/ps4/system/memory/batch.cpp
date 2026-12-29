// Several operations in one call. The first that fails ends it; the ones before it stay done, and the title is told how many they were.
#include "memory/functions.hpp"

namespace nue::legacy::ps4::system::memory {

int32_t sceKernelBatchMap2(BatchEntry* entries, int32_t count, int32_t* done, int32_t flags) {
    int32_t result = 0, i = 0;
    for (; i < count; ++i) {
        if (!entries || !entries[i].bytes) { result = kernel_error(kEINVAL); break; }
        BatchEntry& e = entries[i];
        switch (e.operation) {                                          // the title reads the addresses back from its table
        case BatchOperation::MapDirect: result = sceKernelMapDirectMemory(&e.address, e.bytes, e.protection, flags, static_cast<int64_t>(e.offset), 0); break;
        case BatchOperation::Unmap: result = sceKernelMunmap(e.address, e.bytes); break;
        case BatchOperation::Protect: result = sceKernelMprotect(e.address, e.bytes, e.protection); break;
        case BatchOperation::MapFlexible: result = sceKernelMapFlexibleMemory(&e.address, e.bytes, e.protection, flags); break;
        case BatchOperation::TypeProtect: result = sceKernelMtypeprotect(e.address, e.bytes, e.memory_type, e.protection); break;
        default: result = kernel_error(kEINVAL);
        }
        if (result) break;
    }
    if (done) *done = i;
    return result;
}
int32_t sceKernelBatchMap(BatchEntry* entries, int32_t count, int32_t* done) { return sceKernelBatchMap2(entries, count, done, kMapFixed); }

}  // namespace nue::legacy::ps4::system::memory
