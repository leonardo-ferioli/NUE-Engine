#include "nue_legacy/x86/calls.h"
#include "nue_legacy/x86/host_call.hpp"

namespace nue::legacy::x86 {
namespace {
// A return address stands behind a call: E8 with 32 bits of distance, or FF /2 with 2 to 7 bytes.
bool behind_a_call(const uint8_t* base, uint32_t address) {
    if (address == kReturnToHost) return true;
    if (address < 8) return false;
    if (base[address - 5] == 0xE8) return true;
    for (uint32_t bytes = 2; bytes <= 7; ++bytes)
        if (base[address - bytes] == 0xFF && (base[address - bytes + 1] >> 3 & 7) == 2) return true;
    return false;
}
}  // namespace

void x86_return_to(X86Context& ctx, uint8_t* base, uint32_t target) {
    const FunctionTable::Entry* e = ctx.functions->find(target);
    if (e && e->kind == kFunctionPlain) return e->function(ctx, base);
    if (!behind_a_call(base, target)) x86_call_slow(ctx, base, target);
}

}  // namespace nue::legacy::x86
