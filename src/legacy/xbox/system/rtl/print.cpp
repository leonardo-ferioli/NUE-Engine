// sprintf and its relatives, with the results of Microsoft's library. The text is made first and written afterwards, so an argument may lie where the result goes.
#include "rtl/format.hpp"
#include "rtl/rtl.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::rtl {
namespace {

int32_t RtlVsprintf(X86Context& ctx, uint32_t out, uint32_t text, uint32_t arguments) {
    Kernel& k = Kernel::of(ctx);
    const std::string s = format(k, text, VarArgs(ctx.base, arguments));
    std::memcpy(k.ptr<char>(out), s.c_str(), s.size() + 1);
    return int32_t(s.size());
}
// -1 when it does not fit, and what fits is there. The zero is written only when there is room for it too: exactly `room` characters have none, and are no error.
int32_t RtlVsnprintf(X86Context& ctx, uint32_t out, uint32_t room, uint32_t text, uint32_t arguments) {
    Kernel& k = Kernel::of(ctx);
    const std::string s = format(k, text, VarArgs(ctx.base, arguments));
    std::memcpy(k.ptr<char>(out), s.c_str(), std::min(s.size() + 1, size_t(room)));
    return s.size() > room ? -1 : int32_t(s.size());
}
int32_t RtlSprintf(X86Context& ctx, uint32_t out, uint32_t text, VarArgs arguments) { return RtlVsprintf(ctx, out, text, arguments.address()); }
int32_t RtlSnprintf(X86Context& ctx, uint32_t out, uint32_t room, uint32_t text, VarArgs arguments) { return RtlVsnprintf(ctx, out, room, text, arguments.address()); }
}  // namespace

void add_print(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlSprintf);
    NUE_XBOX_EXPORT(e, RtlSnprintf);
    NUE_XBOX_EXPORT(e, RtlVsprintf);
    NUE_XBOX_EXPORT(e, RtlVsnprintf);
}

}  // namespace nue::legacy::xbox::system::rtl
