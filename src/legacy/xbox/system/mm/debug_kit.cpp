// What only the kernel of a development kit exports, for its debugger. The kit has another 64 MiB for it at 0xB0000000; here the pages come from the same RAM as all others
// and lie in the system region.
#include "mm/mm.hpp"
#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {
uint32_t MmDbgAllocateMemory(X86Context& ctx, uint32_t bytes, uint32_t protection) {
    const uint32_t accepted = system_protection(protection);
    return accepted ? Kernel::of(ctx).memory().allocate_pages(bytes, PageUse::Debugger, accepted) : 0;
}
uint32_t MmDbgFreeMemory(X86Context& ctx, uint32_t address, uint32_t bytes) { return Kernel::of(ctx).memory().release_pages(address, bytes); }      // how many pages
uint32_t MmDbgQueryAvailablePages(X86Context& ctx) { return Kernel::of(ctx).memory().free_pages(); }

// Makes a page writable for a breakpoint. `before` gets what MmDbgReleaseAddress needs to undo that, or 0. The address to write to, 0: no page is there.
uint32_t MmDbgWriteCheck(X86Context& ctx, uint32_t address, Guest<uint32_t> before) {
    Kernel& k = Kernel::of(ctx);
    Memory& m = k.memory();
    seh::touch(ctx, before.address, 4, true);
    uint32_t& saved = *k.ptr(before);
    saved = 0;
    if (address >= kWriteCombined) return address;
    const uint32_t protection = m.protection(address);
    if (!protection || protection & (kPageNoAccess | kPageGuard)) return 0;
    if (protection & kPageReadOnly) {
        saved = protection;
        m.protect(address, 1, (protection & ~uint32_t(kPageReadOnly)) | kPageReadWrite);
    }
    return address;
}
void MmDbgReleaseAddress(X86Context& ctx, uint32_t address, Guest<uint32_t> before) {
    Kernel& k = Kernel::of(ctx);
    seh::touch(ctx, before.address, 4, false);
    if (const uint32_t saved = *k.ptr(before)) k.memory().protect(address, 1, saved);
}
}  // namespace

void add_debug_kit(Exports& e) {
    NUE_XBOX_EXPORT(e, MmDbgAllocateMemory);
    NUE_XBOX_EXPORT(e, MmDbgFreeMemory);
    NUE_XBOX_EXPORT(e, MmDbgQueryAvailablePages);
    NUE_XBOX_EXPORT(e, MmDbgWriteCheck);
    NUE_XBOX_EXPORT(e, MmDbgReleaseAddress);
}

}  // namespace nue::legacy::xbox::system::mm
