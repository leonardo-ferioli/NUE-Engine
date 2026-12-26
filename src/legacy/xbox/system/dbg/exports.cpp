#include "kernel.hpp"
#include "rtl/format.hpp"

namespace nue::legacy::xbox::system {
namespace {
uint32_t DbgPrint(X86Context& ctx, uint32_t text, VarArgs arguments) {
    Kernel& k = Kernel::of(ctx);
    std::string s = format(k, text, arguments);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    k.bridge.log(s);
    return 0;
}
}  // namespace

void add_dbg(Kernel& k) {                                           // package xbox-core
    NUE_XBOX_EXPORT(k.bridge.exports(), DbgPrint);
}

}  // namespace nue::legacy::xbox::system
