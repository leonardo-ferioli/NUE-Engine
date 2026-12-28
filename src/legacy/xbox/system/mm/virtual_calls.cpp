// The four functions of virtual memory. They have no process handle: there is one process. What a title gets back is written only when the call succeeds.
#include "mm/mm.hpp"
#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {
void touch(X86Context& ctx, Guest<uint32_t> p) { seh::touch(ctx, p.address, 4, true); }

NtStatus NtAllocateVirtualMemory(X86Context& ctx, Guest<uint32_t> base, uint32_t zero_bits, Guest<uint32_t> size, uint32_t type, uint32_t protection) {
    Kernel& k = Kernel::of(ctx);
    touch(ctx, base);
    touch(ctx, size);
    return k.virtual_memory.allocate(*k.ptr(base), zero_bits, *k.ptr(size), type, protection);
}
NtStatus NtFreeVirtualMemory(X86Context& ctx, Guest<uint32_t> base, Guest<uint32_t> size, uint32_t type) {
    Kernel& k = Kernel::of(ctx);
    touch(ctx, base);
    touch(ctx, size);
    uint32_t at = *k.ptr(base), bytes = *k.ptr(size);               // copies: a title may keep the two in the memory it frees
    const NtStatus status = k.virtual_memory.free(at, bytes, type);
    if (status >= 0) {
        if (k.memory().mapped(base.address, 4)) *k.ptr(base) = at;
        if (k.memory().mapped(size.address, 4)) *k.ptr(size) = bytes;
    }
    return status;
}
NtStatus NtProtectVirtualMemory(X86Context& ctx, Guest<uint32_t> base, Guest<uint32_t> size, uint32_t protection, Guest<uint32_t> old) {
    Kernel& k = Kernel::of(ctx);
    touch(ctx, base);
    touch(ctx, size);
    touch(ctx, old);
    return k.virtual_memory.protect(*k.ptr(base), *k.ptr(size), protection, *k.ptr(old));
}
NtStatus NtQueryVirtualMemory(X86Context& ctx, uint32_t address, Guest<MemoryInformation> out) {
    Kernel& k = Kernel::of(ctx);
    seh::touch(ctx, out.address, sizeof(MemoryInformation), true);
    return k.virtual_memory.query(address, *k.ptr(out));
}
}  // namespace

void add_virtual_memory(Exports& e) {
    NUE_XBOX_EXPORT(e, NtAllocateVirtualMemory);
    NUE_XBOX_EXPORT(e, NtFreeVirtualMemory);
    NUE_XBOX_EXPORT(e, NtProtectVirtualMemory);
    NUE_XBOX_EXPORT(e, NtQueryVirtualMemory);
}

}  // namespace nue::legacy::xbox::system::mm
