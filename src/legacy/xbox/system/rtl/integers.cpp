// Numbers and their text, in the bases 2, 8, 10 and 16.
#include "rtl/rtl.hpp"

#include <cstring>

namespace nue::legacy::xbox::system::rtl {
namespace {

bool is_base(uint32_t base) { return base == 2 || base == 8 || base == 10 || base == 16; }

// White space, a sign, and with base 0 a prefix in small letters (0x, 0o, 0b): then digits up to the first character that is none. What does not fit in 32 bits is lost.
// `next()` gives the characters one after the other, and 0 when there are no more.
template <class Next> NtStatus read_integer(const Next& next, uint32_t base, uint32_t* value) {
    uint32_t c = next();
    while (c && c <= ' ') c = next();
    const bool negative = c == '-';
    if (c == '-' || c == '+') c = next();
    if (!base) {
        base = 10;
        if (c == '0') {
            c = next();
            const uint32_t named = c == 'x' ? 16 : c == 'o' ? 8 : c == 'b' ? 2 : 0;
            if (named) { base = named; c = next(); }
        }
    } else if (!is_base(base)) {
        return kStatusInvalidParameter;
    }
    uint32_t v = 0;
    for (;; c = next()) {
        const uint32_t digit = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : base;
        if (digit >= base) break;
        v = v * base + digit;
    }
    if (!value) return kStatusAccessViolation;                  // the kernel catches its own fault
    *value = negative ? 0 - v : v;
    return kStatusSuccess;
}

NtStatus RtlCharToInteger(X86Context& ctx, uint32_t text, uint32_t base, Guest<uint32_t> value) {
    Kernel& k = Kernel::of(ctx);
    const uint8_t* at = k.ptr<uint8_t>(text);
    return read_integer([&at]() -> uint32_t { return *at ? *at++ : 0u; }, base, k.ptr(value));
}
NtStatus RtlUnicodeStringToInteger(X86Context& ctx, Guest<UnicodeString> string, uint32_t base, Guest<uint32_t> value) {
    Kernel& k = Kernel::of(ctx);
    const UnicodeString s = *k.ptr(string);
    if (s.Length < 2) {
        if (value) *k.ptr(value) = 0;
        return kStatusInvalidParameter;
    }
    const uint16_t *at = k.ptr<uint16_t>(s.Buffer), *const end = at + s.Length / 2u;
    return read_integer([&at, end]() -> uint32_t { return at < end ? *at++ : 0u; }, base, k.ptr(value));
}

// Capital letters. A negative `width` is a width to fill with zeros.
std::string digits_of(uint32_t value, uint32_t base, int32_t width) {
    std::string out;
    do out.insert(out.begin(), "0123456789ABCDEF"[value % base]); while (value /= base);
    if (width < 0 && width > -0x10000 && out.size() < size_t(-width)) out.insert(0, size_t(-width) - out.size(), '0');
    return out;
}
// `room` characters, and the zero only when it fits after them too.
NtStatus RtlIntegerToChar(X86Context& ctx, uint32_t value, uint32_t base, int32_t room, uint32_t text) {
    if (!base) base = 10;
    if (!is_base(base)) return kStatusInvalidParameter;
    const std::string digits = digits_of(value, base, room);
    const uint32_t characters = room < 0 ? 0u - uint32_t(room) : uint32_t(room);
    if (digits.size() > characters) return kStatusBufferOverflow;
    if (!text) return kStatusAccessViolation;
    std::memcpy(Kernel::of(ctx).ptr<char>(text), digits.c_str(), digits.size() + (digits.size() < characters ? 1 : 0));
    return kStatusSuccess;
}
NtStatus RtlIntegerToUnicodeString(X86Context& ctx, uint32_t value, uint32_t base, Guest<UnicodeString> string) {
    if (!base) base = 10;
    if (!is_base(base)) return kStatusInvalidParameter;
    Kernel& k = Kernel::of(ctx);
    const std::string digits = digits_of(value, base, 0);
    UnicodeString& s = *k.ptr(string);
    const uint32_t bytes = uint32_t(digits.size()) * 2;
    s.Length = uint16_t(bytes);
    if (bytes + 2 > s.MaximumLength) return kStatusBufferOverflow;
    uint16_t* const to = k.ptr<uint16_t>(s.Buffer);
    for (size_t n = 0; n < digits.size(); ++n) to[n] = uint8_t(digits[n]);
    to[digits.size()] = 0;
    return kStatusSuccess;
}
}  // namespace

void add_integers(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlCharToInteger);
    NUE_XBOX_EXPORT(e, RtlUnicodeStringToInteger);
    NUE_XBOX_EXPORT(e, RtlIntegerToChar);
    NUE_XBOX_EXPORT(e, RtlIntegerToUnicodeString);
}

}  // namespace nue::legacy::xbox::system::rtl
