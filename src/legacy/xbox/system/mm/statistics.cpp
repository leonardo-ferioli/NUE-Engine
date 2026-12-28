#include "mm/mm.hpp"
#include "seh/seh.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {
struct MmStatistics {
    uint32_t Length, TotalPhysicalPages, AvailablePages, VirtualMemoryBytesCommitted, VirtualMemoryBytesReserved, CachePagesCommitted, PoolPagesCommitted, StackPagesCommitted, ImagePagesCommitted;
};
static_assert(sizeof(MmStatistics) == 36);

NtStatus MmQueryStatistics(X86Context& ctx, Guest<MmStatistics> out) {
    Kernel& k = Kernel::of(ctx);
    if (!out) return kStatusInvalidParameter;
    seh::touch(ctx, out.address, sizeof(MmStatistics), true);
    if (k.ptr(out)->Length != sizeof(MmStatistics)) return kStatusInvalidParameter;
    const Memory& m = k.memory();
    const uint32_t reserved = k.virtual_memory.reserved_bytes(), image = m.pages(PageUse::Image);     // in this order: the first call counts the image's pages as such
    *k.ptr(out) = {uint32_t(sizeof(MmStatistics)), m.ram_bytes() / kPage, m.free_pages(), (m.pages(PageUse::User) + image) * kPage, reserved,
                   m.pages(PageUse::Cache), m.pages(PageUse::Pool), m.pages(PageUse::Stack), image};
    return kStatusSuccess;
}
}  // namespace

void add_statistics(Exports& e) { NUE_XBOX_EXPORT(e, MmQueryStatistics); }

}  // namespace nue::legacy::xbox::system::mm
