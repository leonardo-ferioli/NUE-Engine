#include "kernel.hpp"

namespace nue::legacy::xbox::system {
namespace {
uint32_t InterlockedIncrement(X86Context& ctx, Guest<uint32_t> value) { return ++*value.in(ctx); }
uint32_t InterlockedDecrement(X86Context& ctx, Guest<uint32_t> value) { return --*value.in(ctx); }
}  // namespace

void add_ke(Kernel& k) {                                            // package xbox-ke
    NUE_XBOX_EXPORT(k.bridge.exports(), InterlockedIncrement);
    NUE_XBOX_EXPORT(k.bridge.exports(), InterlockedDecrement);
    k.add_variable(156, 4);                                         // KeTickCount
}

}  // namespace nue::legacy::xbox::system
