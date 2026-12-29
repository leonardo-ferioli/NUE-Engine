// 64-bit arithmetic for a processor of 32, bytes in the other order, access masks.
#include "rtl/rtl.hpp"

namespace nue::legacy::xbox::system::rtl {
namespace {

// The low 64 bits of the product.
int64_t RtlExtendedIntegerMultiply(X86Context&, int64_t a, int32_t b) { return int64_t(uint64_t(a) * uint64_t(int64_t(b))); }

// Without signs, whatever the prototype says: -300 / 8 is 0x1FFFFFFFFFFFFFDA with 4 over.
uint64_t RtlExtendedLargeIntegerDivide(X86Context& ctx, uint64_t dividend, uint32_t divisor, Guest<uint32_t> remainder) {
    Kernel& k = Kernel::of(ctx);
    if (!divisor) {
        k.raise(ctx, kStatusIntegerDivideByZero);
        return 0;                                               // a handler that said "continue"
    }
    if (remainder) *k.ptr(remainder) = uint32_t(dividend % divisor);
    return dividend / divisor;
}

// Division by a number that is known when the caller is compiled: the high half of the product with a rounded 2^(64 + shift) / divisor. The sign is put back afterwards, so
// that the result is cut off towards zero.
uint64_t high_product(uint64_t a, uint64_t b) {
    const uint64_t al = uint32_t(a), ah = a >> 32, bl = uint32_t(b), bh = b >> 32;
    const uint64_t low = al * bl, middle = ah * bl + (low >> 32), other = al * bh + uint32_t(middle);
    return ah * bh + (middle >> 32) + (other >> 32);
}
int64_t RtlExtendedMagicDivide(X86Context&, int64_t dividend, uint64_t magic, uint8_t shift) {
    const uint64_t size = dividend < 0 ? 0 - uint64_t(dividend) : uint64_t(dividend);
    const uint64_t quotient = high_product(size, magic) >> (shift & 63);
    return int64_t(dividend < 0 ? 0 - quotient : quotient);
}

uint32_t RtlUlongByteSwap(X86Context&, uint32_t v) { return v >> 24 | (v >> 8 & 0xFF00) | (v << 8 & 0xFF0000) | v << 24; }
uint16_t RtlUshortByteSwap(X86Context&, uint16_t v) { return uint16_t(v >> 8 | v << 8); }

// "Read", "write", "execute" and "all" of a mask become what they mean for a kind of object.
struct GenericMapping { uint32_t read, write, execute, all; };
void RtlMapGenericMask(X86Context& ctx, Guest<uint32_t> mask, Guest<GenericMapping> mapping) {
    Kernel& k = Kernel::of(ctx);
    const GenericMapping m = *k.ptr(mapping);
    uint32_t& access = *k.ptr(mask);
    if (access & 0x80000000) access |= m.read;
    if (access & 0x40000000) access |= m.write;
    if (access & 0x20000000) access |= m.execute;
    if (access & 0x10000000) access |= m.all;
    access &= 0x0FFFFFFF;
}
}  // namespace

void add_arithmetic(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlExtendedIntegerMultiply);
    NUE_XBOX_EXPORT(e, RtlExtendedLargeIntegerDivide);
    NUE_XBOX_EXPORT(e, RtlExtendedMagicDivide);
    NUE_XBOX_EXPORT(e, RtlUlongByteSwap);
    NUE_XBOX_EXPORT(e, RtlUshortByteSwap);
    NUE_XBOX_EXPORT(e, RtlMapGenericMask);
}

}  // namespace nue::legacy::xbox::system::rtl
