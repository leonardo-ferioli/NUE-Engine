// The table of the functions above. A title may put functions of its own in their places (a newer library than the console's), and asks at the same time for the console's.
#include "xc/xc.hpp"

namespace nue::legacy::xbox::system::xc {
namespace {

struct Vector { uint32_t function[kSlots]; };
static_assert(sizeof(Vector) == 64);

// An empty place in `replacement` leaves the function that is there. What `rom` gets goes past the replacements, so that a title's function may call the one it stands for.
void XcUpdateCrypto(X86Context& ctx, Guest<Vector> replacement, Guest<Vector> rom) {
    Kernel& k = Kernel::of(ctx);
    Functions& f = k.state<Functions>();
    const Vector own = replacement ? *k.ptr(replacement) : Vector{};
    if (rom) for (uint32_t n = 0; n < kSlots; ++n) k.ptr(rom)->function[n] = f.original[n];
    for (uint32_t n = 0; n < kSlots; ++n) if (own.function[n]) f.replaced[n] = own.function[n];
}
// The console's does nothing either: every operation is answered with 0. It is a place in the table for a library that a title brings.
uint32_t XcCryptService(X86Context&, uint32_t, uint32_t) { return 0; }
}  // namespace

void add_vector(Kernel& k) {
    NUE_XBOX_CRYPTO(k, CryptService, XcCryptService);
    NUE_XBOX_EXPORT(k.bridge.exports(), XcUpdateCrypto);
}

}  // namespace nue::legacy::xbox::system::xc
