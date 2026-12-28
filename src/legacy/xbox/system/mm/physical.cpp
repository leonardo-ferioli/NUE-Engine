// From addresses of the title to addresses of the chips, and what a page allows.
//
// The two views at the top of the address space are not RAM to the processor: 0xF0000000 is the graphics chip's window on RAM and 0xF8000000 the registers. Their physical
// address is the same number, and the chips, which look at 27 bits, find the right byte.
#include "mm/mm.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {
bool is_same_address(uint32_t address) { return address >= kWriteCombined; }

// 0: no page is there.
uint32_t MmGetPhysicalAddress(X86Context& ctx, uint32_t address) {
    if (is_same_address(address)) return address;
    const uint32_t physical = Kernel::of(ctx).memory().physical_address(address);
    return physical == 0xFFFFFFFF ? 0 : physical;
}
bool MmIsAddressValid(X86Context& ctx, uint32_t address) {
    if (is_same_address(address)) return true;
    const uint32_t protection = Kernel::of(ctx).memory().protection(address);
    return protection && !(protection & (kPageNoAccess | kPageGuard));
}

// A page that a chip was told about keeps its physical address until it is unlocked as often as it was locked.
void MmLockUnlockBufferPages(X86Context& ctx, uint32_t address, uint32_t bytes, uint8_t unlock) {
    Kernel& k = Kernel::of(ctx);
    if (is_same_address(address)) return;
    for (uint64_t at = address & ~(kPage - 1); at < uint64_t(address) + bytes && at < kWriteCombined; at += kPage) {
        const uint32_t physical = k.memory().physical_address(uint32_t(at));
        if (physical != 0xFFFFFFFF) k.memory().lock(physical, !unlock);
        else k.log_once("xbox: MmLockUnlockBufferPages: no memory at " + Kernel::hex(uint32_t(at)));
    }
}
void MmLockUnlockPhysicalPage(X86Context& ctx, uint32_t physical, uint8_t unlock) { Kernel::of(ctx).memory().lock(physical, !unlock); }

// An address for something with a physical one. Registers and the window at 0xF0000000 have theirs. The console makes a new one in the system region for RAM; here the title
// gets one where those bytes already are.
uint32_t MmMapIoSpace(X86Context& ctx, uint32_t physical, uint32_t bytes, uint32_t protection) {
    Kernel& k = Kernel::of(ctx);
    if (!bytes || !system_protection(protection)) return 0;
    if (is_same_address(physical)) return physical;
    const Memory& m = k.memory();
    const uint32_t address = m.guest_address(physical);
    bool in_a_row = address != 0;
    for (uint64_t at = uint64_t(physical & ~(kPage - 1)) + kPage; in_a_row && at < uint64_t(physical) + bytes; at += kPage)
        in_a_row = at < m.ram_bytes() && m.guest_address(uint32_t(at)) == address + (uint32_t(at) - physical);
    if (!in_a_row) {
        k.log_once("xbox: MmMapIoSpace: " + Kernel::hex(bytes) + " bytes at the physical address " + Kernel::hex(physical) + " are not in one piece");
        return 0;
    }
    const bool in_window = address - kRamBegin < m.ram_bytes();
    return in_window && protection & kPageWriteCombine ? address - kRamBegin + kWriteCombined : address;
}
void MmUnmapIoSpace(X86Context&, uint32_t, uint32_t) {}             // nothing was made for it

// What a page allows, in the words of its table: PAGE_EXECUTE_READWRITE reads back as PAGE_READWRITE. 0: no page.
uint32_t MmQueryAddressProtect(X86Context& ctx, uint32_t address) {
    if (address >= kHardware) return kPageReadWrite | kPageNoCache;
    if (address >= kWriteCombined) return kPageReadWrite | kPageWriteCombine;
    return Kernel::of(ctx).memory().protection(address);
}
void MmSetAddressProtect(X86Context& ctx, uint32_t address, uint32_t bytes, uint32_t protection) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t accepted = system_protection(protection);
    if (!bytes) return;
    if (!accepted) return k.log_once("xbox: MmSetAddressProtect does not accept the protection " + Kernel::hex(protection));
    if (!is_same_address(address)) k.memory().protect(address, bytes, accepted);      // the views have one table entry for 4 MiB: they stay as they are
}
}  // namespace

void add_physical(Exports& e) {
    NUE_XBOX_EXPORT(e, MmGetPhysicalAddress);
    NUE_XBOX_EXPORT(e, MmIsAddressValid);
    NUE_XBOX_EXPORT(e, MmLockUnlockBufferPages);
    NUE_XBOX_EXPORT(e, MmLockUnlockPhysicalPage);
    NUE_XBOX_EXPORT(e, MmMapIoSpace);
    NUE_XBOX_EXPORT(e, MmUnmapIoSpace);
    NUE_XBOX_EXPORT(e, MmQueryAddressProtect);
    NUE_XBOX_EXPORT(e, MmSetAddressProtect);
}

}  // namespace nue::legacy::xbox::system::mm
