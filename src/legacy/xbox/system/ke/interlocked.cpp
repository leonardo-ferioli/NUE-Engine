// Interlocked...: one step for the title. The console has one processor and so has this: nothing else runs in between.
#include "ke/ke.hpp"

namespace nue::legacy::xbox::system::ke {
namespace {
uint32_t InterlockedIncrement(X86Context& ctx, Guest<uint32_t> value) { return ++*Kernel::of(ctx).ptr(value); }
uint32_t InterlockedDecrement(X86Context& ctx, Guest<uint32_t> value) { return --*Kernel::of(ctx).ptr(value); }
uint32_t InterlockedExchange(X86Context& ctx, Guest<uint32_t> value, uint32_t to) { return std::exchange(*Kernel::of(ctx).ptr(value), to); }
uint32_t InterlockedExchangeAdd(X86Context& ctx, Guest<uint32_t> value, uint32_t more) {
    uint32_t& v = *Kernel::of(ctx).ptr(value);
    return std::exchange(v, v + more);
}
uint32_t InterlockedCompareExchange(X86Context& ctx, Guest<uint32_t> value, uint32_t to, uint32_t if_it_is) {
    uint32_t& v = *Kernel::of(ctx).ptr(value);
    const uint32_t before = v;
    if (before == if_it_is) v = to;
    return before;
}
}  // namespace

void add_interlocked(Exports& e) {
    NUE_XBOX_EXPORT(e, InterlockedIncrement);
    NUE_XBOX_EXPORT(e, InterlockedDecrement);
    NUE_XBOX_EXPORT(e, InterlockedExchange);
    NUE_XBOX_EXPORT(e, InterlockedExchangeAdd);
    NUE_XBOX_EXPORT(e, InterlockedCompareExchange);
}

}  // namespace nue::legacy::xbox::system::ke
