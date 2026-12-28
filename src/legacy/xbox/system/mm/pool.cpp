// The kernel's pool. There is one, for every kind of memory. Blocks up to 4080 bytes share pages; larger ones get pages of their own and begin on one.
#include "mm/mm.hpp"

namespace nue::legacy::xbox::system::mm {
namespace {
constexpr uint32_t kNone = 'N' | 'o' << 8 | 'n' << 16 | uint32_t('e') << 24;

// Zeroed here; on the console the block has what its last owner left. The tag lies in the last 4 bytes before a block that shares its page, where a debugger looks for it.
uint32_t ExAllocatePoolWithTag(X86Context& ctx, uint32_t bytes, uint32_t tag) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t block = k.allocate(bytes);
    if (block % kPage) *k.ptr<uint32_t>(block - 4) = tag;
    return block;
}
uint32_t ExAllocatePool(X86Context& ctx, uint32_t bytes) { return ExAllocatePoolWithTag(ctx, bytes, kNone); }
void ExFreePool(X86Context& ctx, uint32_t block) {
    Kernel& k = Kernel::of(ctx);
    if (block && !k.memory().free_system(block)) k.log_once("xbox: ExFreePool: no block begins at " + Kernel::hex(block));
}
// How much of it the title may use: the size it asked for, up to 8 bytes or to whole pages.
uint32_t ExQueryPoolBlockSize(X86Context& ctx, uint32_t block) { return Kernel::of(ctx).memory().system_size(block); }
}  // namespace

void add_pool(Exports& e) {
    NUE_XBOX_EXPORT(e, ExAllocatePool);
    NUE_XBOX_EXPORT(e, ExAllocatePoolWithTag);
    NUE_XBOX_EXPORT(e, ExFreePool);
    NUE_XBOX_EXPORT(e, ExQueryPoolBlockSize);
}

}  // namespace nue::legacy::xbox::system::mm
