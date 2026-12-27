#include "kernel.hpp"

namespace nue::legacy::xbox::system {
namespace {
uint32_t InterlockedIncrement(X86Context& ctx, Guest<uint32_t> value) { return ++*Kernel::of(ctx).ptr(value); }
uint32_t InterlockedDecrement(X86Context& ctx, Guest<uint32_t> value) { return --*Kernel::of(ctx).ptr(value); }
}  // namespace

void add_ke(Kernel& k) {                                            // package xbox-ke
    NUE_XBOX_EXPORT(k.bridge.exports(), InterlockedIncrement);
    NUE_XBOX_EXPORT(k.bridge.exports(), InterlockedDecrement);
}

}  // namespace nue::legacy::xbox::system
