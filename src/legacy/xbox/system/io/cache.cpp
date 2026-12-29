// The file cache of the console, in pages of its 64 MiB. A title makes it larger while it loads and gives the pages back afterwards. The host caches files itself and the title's memory
// pays nothing for it: only the number is kept.
#include "io/files.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
constexpr uint32_t kMostPages = 2048;                               // 8 MiB
struct FileCache { uint32_t pages = 16; };                          // what the kernel begins with

NtStatus FscSetCacheSize(X86Context& ctx, uint32_t pages) {
    if (pages > kMostPages) return kStatusInvalidParameter;
    Kernel::of(ctx).state<FileCache>().pages = pages;
    return kStatusSuccess;
}
uint32_t FscGetCacheSize(X86Context& ctx) { return Kernel::of(ctx).state<FileCache>().pages; }
void FscInvalidateIdleBlocks(X86Context&) {}
}  // namespace

void add_cache(Exports& e) {
    NUE_XBOX_EXPORT(e, FscSetCacheSize);
    NUE_XBOX_EXPORT(e, FscGetCacheSize);
    NUE_XBOX_EXPORT(e, FscInvalidateIdleBlocks);
}

}  // namespace nue::legacy::xbox::system::io
