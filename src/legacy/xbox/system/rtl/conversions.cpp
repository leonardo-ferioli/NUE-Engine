// Between 8-bit characters and UTF-16. The console has no code pages: a byte is the character of Unicode with the same number, and a character above 0xFF becomes '?'.
#include "rtl/rtl.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system::rtl {

// Length is set whatever comes of it; the text only when all of it fits, with its zero.
NtStatus to_unicode(Kernel& k, UnicodeString& d, const AnsiString& s, bool allocate) {
    const uint32_t total = (s.Length + 1u) * 2u;
    if (total > 0xFFFF) return kStatusInvalidParameter2;
    d.Length = uint16_t(total - 2);
    if (allocate) {
        d.MaximumLength = uint16_t(total);
        d.Buffer = k.allocate(total);
        if (!d.Buffer) return kStatusNoMemory;
    } else if (total > d.MaximumLength) {
        return kStatusBufferOverflow;
    }
    uint16_t* const to = k.ptr<uint16_t>(d.Buffer);
    const uint8_t* const from = k.ptr<uint8_t>(s.Buffer);
    for (uint32_t n = 0; n < s.Length; ++n) to[n] = from[n];
    to[s.Length] = 0;
    return kStatusSuccess;
}

namespace {
NtStatus RtlAnsiStringToUnicodeString(X86Context& ctx, Guest<UnicodeString> destination, Guest<AnsiString> source, uint8_t allocate) {
    Kernel& k = Kernel::of(ctx);
    return to_unicode(k, *k.ptr(destination), *k.ptr(source), allocate);
}
// The other way what fits is written, with its zero, although the status says that not all did.
NtStatus RtlUnicodeStringToAnsiString(X86Context& ctx, Guest<AnsiString> destination, Guest<UnicodeString> source, uint8_t allocate) {
    Kernel& k = Kernel::of(ctx);
    AnsiString& d = *k.ptr(destination);
    const UnicodeString s = *k.ptr(source);
    uint32_t n = s.Length / 2u;
    NtStatus status = kStatusSuccess;
    if (allocate) {
        const uint32_t buffer = k.allocate(n + 1);
        d = {uint16_t(n), uint16_t(n + 1), buffer};
        if (!buffer) return kStatusNoMemory;
    } else if (n >= d.MaximumLength) {
        if (!d.MaximumLength) return kStatusBufferOverflow;
        n = d.MaximumLength - 1u;
        status = kStatusBufferOverflow;
    }
    d.Length = uint16_t(n);
    uint8_t* const to = k.ptr<uint8_t>(d.Buffer);
    const uint16_t* const from = k.ptr<uint16_t>(s.Buffer);
    for (uint32_t i = 0; i < n; ++i) to[i] = to_byte(from[i]);
    to[n] = 0;
    return status;
}

// Without strings around them: as many characters as fit, no zero, and how many bytes were written for who asks.
NtStatus RtlMultiByteToUnicodeN(X86Context& ctx, uint32_t destination, uint32_t room, Guest<uint32_t> written, uint32_t source, uint32_t bytes) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t n = std::min(room / 2, bytes);
    uint16_t* const to = k.ptr<uint16_t>(destination);
    const uint8_t* const from = k.ptr<uint8_t>(source);
    for (uint32_t i = 0; i < n; ++i) to[i] = from[i];
    if (written) *k.ptr(written) = n * 2;
    return kStatusSuccess;
}
template <bool Capitals> NtStatus to_bytes(X86Context& ctx, uint32_t destination, uint32_t room, Guest<uint32_t> written, uint32_t source, uint32_t bytes) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t n = std::min(room, bytes / 2);
    uint8_t* const to = k.ptr<uint8_t>(destination);
    const uint16_t* const from = k.ptr<uint16_t>(source);
    for (uint32_t i = 0; i < n; ++i) to[i] = to_byte(Capitals ? to_upper(from[i]) : from[i]);
    if (written) *k.ptr(written) = n;
    return kStatusSuccess;
}
NtStatus RtlUnicodeToMultiByteN(X86Context& ctx, uint32_t destination, uint32_t room, Guest<uint32_t> written, uint32_t source, uint32_t bytes) {
    return to_bytes<false>(ctx, destination, room, written, source, bytes);
}
NtStatus RtlUpcaseUnicodeToMultiByteN(X86Context& ctx, uint32_t destination, uint32_t room, Guest<uint32_t> written, uint32_t source, uint32_t bytes) {
    return to_bytes<true>(ctx, destination, room, written, source, bytes);
}
// How many bytes the result has: the text does not matter.
NtStatus RtlMultiByteToUnicodeSize(X86Context& ctx, Guest<uint32_t> size, uint32_t, uint32_t bytes) {
    *Kernel::of(ctx).ptr(size) = bytes * 2;
    return kStatusSuccess;
}
NtStatus RtlUnicodeToMultiByteSize(X86Context& ctx, Guest<uint32_t> size, uint32_t, uint32_t bytes) {
    *Kernel::of(ctx).ptr(size) = bytes / 2;
    return kStatusSuccess;
}
}  // namespace

void add_conversions(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlAnsiStringToUnicodeString);
    NUE_XBOX_EXPORT(e, RtlUnicodeStringToAnsiString);
    NUE_XBOX_EXPORT(e, RtlMultiByteToUnicodeN);
    NUE_XBOX_EXPORT(e, RtlUnicodeToMultiByteN);
    NUE_XBOX_EXPORT(e, RtlUpcaseUnicodeToMultiByteN);
    NUE_XBOX_EXPORT(e, RtlMultiByteToUnicodeSize);
    NUE_XBOX_EXPORT(e, RtlUnicodeToMultiByteSize);
}

}  // namespace nue::legacy::xbox::system::rtl
