// Whole pages in the kernel's region at 0xD0000000, and stacks there.
#include "mm/mm.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {

uint32_t MmAllocateSystemMemory(X86Context& ctx, uint32_t bytes, uint32_t protection) {
    const uint32_t accepted = system_protection(protection);
    return accepted ? Kernel::of(ctx).memory().allocate_pages(bytes, PageUse::System, accepted) : 0;
}
// How many pages it gave back. With 0 bytes: all from `address` to the end of the allocation.
uint32_t MmFreeSystemMemory(X86Context& ctx, uint32_t address, uint32_t bytes) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t pages = k.memory().release_pages(address, bytes);
    if (!pages) k.log_once("xbox: MmFreeSystemMemory: nothing was allocated at " + Kernel::hex(address));
    return pages;
}

// The address behind the stack's last byte, where its use begins. Below the stack is an address without a page.
uint32_t MmCreateKernelStack(X86Context& ctx, uint32_t bytes, uint8_t of_debugger) {
    const uint32_t stack = Kernel::of(ctx).memory().allocate_pages(bytes, of_debugger ? PageUse::Debugger : PageUse::Stack, kPageReadWrite, kPage, true);
    return stack ? stack + ((bytes + kPage - 1) & ~(kPage - 1)) : 0;
}
void MmDeleteKernelStack(X86Context& ctx, uint32_t base, uint32_t limit) {
    Kernel& k = Kernel::of(ctx);
    if (base <= limit || !k.memory().release_pages(limit, base - limit)) k.log_once("xbox: MmDeleteKernelStack: no stack from " + Kernel::hex(limit) + " to " + Kernel::hex(base));
}
}  // namespace

void add_system_memory(Exports& e) {
    NUE_XBOX_EXPORT(e, MmAllocateSystemMemory);
    NUE_XBOX_EXPORT(e, MmFreeSystemMemory);
    NUE_XBOX_EXPORT(e, MmCreateKernelStack);
    NUE_XBOX_EXPORT(e, MmDeleteKernelStack);
}

}  // namespace nue::legacy::xbox::system::mm
