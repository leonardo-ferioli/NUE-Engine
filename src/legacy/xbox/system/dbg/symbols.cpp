// The kernel tells the debugger that an image came or went. Without one it is a line in the log.
#include "dbg/dbg.hpp"

namespace nue::legacy::xbox::system::dbg {
namespace {
void say(X86Context& ctx, const char* what, uint32_t file, uint32_t base, uint32_t process) {
    Kernel& k = Kernel::of(ctx);
    k.bridge.log(std::string("xbox: symbols ") + what + ": " + std::string(k.text(file)) + " at " + Kernel::hex(base) + " (process " + Kernel::hex(process) + ")");
}
void DbgLoadImageSymbols(X86Context& ctx, uint32_t file, uint32_t base, uint32_t process) { say(ctx, "wanted", file, base, process); }
void DbgUnLoadImageSymbols(X86Context& ctx, uint32_t file, uint32_t base, uint32_t process) { say(ctx, "no longer wanted", file, base, process); }
}  // namespace

void add_symbols(Exports& e) {
    NUE_XBOX_EXPORT(e, DbgLoadImageSymbols);
    NUE_XBOX_EXPORT(e, DbgUnLoadImageSymbols);
}

}  // namespace nue::legacy::xbox::system::dbg
