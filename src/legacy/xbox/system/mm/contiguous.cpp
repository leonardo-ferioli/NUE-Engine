// RAM in one piece: what a title gives to the graphics chip, the audio processor and the disk. Its address is 0x80000000 + the physical one, and it is there again at
// 0xF0000000, where writes are combined; a title may use the second address in every call here.
#include "mm/mm.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {

// `lowest` and `highest` are physical addresses. An alignment below a page is one of a page.
uint32_t MmAllocateContiguousMemoryEx(X86Context& ctx, uint32_t bytes, uint32_t lowest, uint32_t highest, uint32_t alignment, uint32_t protection) {
    const uint32_t accepted = system_protection(protection);
    return accepted ? Kernel::of(ctx).memory().allocate_contiguous(bytes, lowest, highest, alignment, accepted) : 0;
}
uint32_t MmAllocateContiguousMemory(X86Context& ctx, uint32_t bytes) { return MmAllocateContiguousMemoryEx(ctx, bytes, 0, 0xFFFFFFFF, 0, kPageReadWrite); }
void MmFreeContiguousMemory(X86Context& ctx, uint32_t address) {
    Kernel& k = Kernel::of(ctx);
    if (!k.memory().free_contiguous(address)) k.log_once("xbox: MmFreeContiguousMemory: nothing was allocated at " + Kernel::hex(address));
}
// Of any allocation in whole pages, from the page of `address` to its end.
uint32_t MmQueryAllocationSize(X86Context& ctx, uint32_t address) {
    Memory& m = Kernel::of(ctx).memory();
    const uint32_t bytes = m.contiguous_size(address);
    return bytes ? bytes : m.system_size(address & ~(kPage - 1));
}
// The next executable finds these pages as they are. Starting it is the host program's: the mark is kept until then, and nobody reads it yet.
void MmPersistContiguousMemory(X86Context& ctx, uint32_t address, uint32_t bytes, uint8_t persist) { Kernel::of(ctx).memory().persist(address, bytes, persist); }

// The end of the graphics chip's instance memory, and how much RAM lies behind it. Direct3D says how much of it it needs, and the pages below that are free from then on.
uint32_t MmClaimGpuInstanceMemory(X86Context& ctx, uint32_t bytes, Guest<uint32_t> behind) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t end = k.memory().claim_instance_memory(bytes);
    if (behind) *k.ptr(behind) = kRamBegin + k.memory().ram_bytes() - end;
    return end;
}
}  // namespace

void add_contiguous(Exports& e) {
    NUE_XBOX_EXPORT(e, MmAllocateContiguousMemory);
    NUE_XBOX_EXPORT(e, MmAllocateContiguousMemoryEx);
    NUE_XBOX_EXPORT(e, MmFreeContiguousMemory);
    NUE_XBOX_EXPORT(e, MmQueryAllocationSize);
    NUE_XBOX_EXPORT(e, MmPersistContiguousMemory);
    NUE_XBOX_EXPORT(e, MmClaimGpuInstanceMemory);
}

}  // namespace nue::legacy::xbox::system::mm
