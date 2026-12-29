// Counted strings of UTF-16. Both lengths are bytes.
#include "rtl/rtl.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::rtl {
namespace {

void RtlInitUnicodeString(X86Context& ctx, Guest<UnicodeString> string, uint32_t text) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t bytes = text ? length_of(k.ptr<uint16_t>(text)) * 2 : 0;
    *k.ptr(string) = {uint16_t(bytes), uint16_t(text ? bytes + 2 : 0), text};
}
// A copy of the text in the pool, for RtlFreeUnicodeString.
uint8_t RtlCreateUnicodeString(X86Context& ctx, Guest<UnicodeString> string, uint32_t text) {
    Kernel& k = Kernel::of(ctx);
    const uint32_t bytes = length_of(k.ptr<uint16_t>(text)) * 2 + 2;
    if (bytes > 0xFFFF) return 0;
    const uint32_t copy = k.allocate(bytes);
    if (!copy) return 0;
    std::memcpy(k.ptr<uint8_t>(copy), k.ptr<uint8_t>(text), bytes);
    *k.ptr(string) = {uint16_t(bytes - 2), uint16_t(bytes), copy};
    return 1;
}
void RtlFreeUnicodeString(X86Context& ctx, Guest<UnicodeString> string) {
    Kernel& k = Kernel::of(ctx);
    UnicodeString& s = *k.ptr(string);
    if (s.Buffer) k.free(s.Buffer);
    s = {};
}

// A zero after the text when there is room for one: this and the two that append write it, those of 8 bits do not.
void end_with_zero(Kernel& k, const UnicodeString& s) {
    if (s.Length + 2 <= s.MaximumLength) *k.ptr<uint16_t>(s.Buffer + s.Length / 2u * 2u) = 0;
}
void RtlCopyUnicodeString(X86Context& ctx, Guest<UnicodeString> destination, Guest<UnicodeString> source) {
    Kernel& k = Kernel::of(ctx);
    UnicodeString& d = *k.ptr(destination);
    if (!source) { d.Length = 0; return; }
    const UnicodeString s = *k.ptr(source);
    const uint16_t n = std::min(s.Length, d.MaximumLength);
    std::memmove(k.ptr<uint8_t>(d.Buffer), k.ptr<uint8_t>(s.Buffer), n);
    d.Length = n;
    end_with_zero(k, d);
}
NtStatus append(Kernel& k, UnicodeString& d, uint32_t text, uint32_t bytes) {
    if (!bytes) return kStatusSuccess;
    if (d.Length + bytes > d.MaximumLength) return kStatusBufferTooSmall;
    std::memmove(k.ptr<uint8_t>(d.Buffer + d.Length), k.ptr<uint8_t>(text), bytes);
    d.Length = uint16_t(d.Length + bytes);
    end_with_zero(k, d);
    return kStatusSuccess;
}
NtStatus RtlAppendUnicodeStringToString(X86Context& ctx, Guest<UnicodeString> destination, Guest<UnicodeString> source) {
    Kernel& k = Kernel::of(ctx);
    const UnicodeString s = source ? *k.ptr(source) : UnicodeString{};
    return append(k, *k.ptr(destination), s.Buffer, s.Length);
}
NtStatus RtlAppendUnicodeToString(X86Context& ctx, Guest<UnicodeString> destination, uint32_t text) {
    Kernel& k = Kernel::of(ctx);
    return append(k, *k.ptr(destination), text, text ? length_of(k.ptr<uint16_t>(text)) * 2 : 0);
}

// The distance of the first two characters that differ, else that of the lengths in bytes.
int32_t RtlCompareUnicodeString(X86Context& ctx, Guest<UnicodeString> first, Guest<UnicodeString> second, uint8_t ignore_case) {
    Kernel& k = Kernel::of(ctx);
    const UnicodeString a = *k.ptr(first), b = *k.ptr(second);
    const uint16_t *x = k.ptr<uint16_t>(a.Buffer), *y = k.ptr<uint16_t>(b.Buffer);
    for (uint32_t n = 0; n < std::min(a.Length, b.Length) / 2u; ++n) {
        const uint16_t p = ignore_case ? to_upper(x[n]) : x[n], q = ignore_case ? to_upper(y[n]) : y[n];
        if (p != q) return p - q;
    }
    return a.Length - b.Length;
}
uint8_t RtlEqualUnicodeString(X86Context& ctx, Guest<UnicodeString> first, Guest<UnicodeString> second, uint8_t ignore_case) {
    Kernel& k = Kernel::of(ctx);
    return k.ptr(first)->Length == k.ptr(second)->Length && RtlCompareUnicodeString(ctx, first, second, ignore_case) == 0;
}

// An allocated result is exactly as long as the text: no zero follows it. Both strings may be the same one.
template <uint16_t (*Convert)(uint16_t)> NtStatus change_case(X86Context& ctx, Guest<UnicodeString> destination, Guest<UnicodeString> source, uint8_t allocate) {
    Kernel& k = Kernel::of(ctx);
    UnicodeString& d = *k.ptr(destination);
    const UnicodeString s = *k.ptr(source);
    if (allocate) {
        d.MaximumLength = s.Length;
        d.Buffer = k.allocate(s.Length);
        if (!d.Buffer) return kStatusNoMemory;
    } else if (s.Length > d.MaximumLength) {
        return kStatusBufferOverflow;
    }
    uint16_t* const to = k.ptr<uint16_t>(d.Buffer);
    const uint16_t* const from = k.ptr<uint16_t>(s.Buffer);
    for (uint32_t n = 0; n < s.Length / 2u; ++n) to[n] = Convert(from[n]);
    d.Length = s.Length;
    return kStatusSuccess;
}
NtStatus RtlUpcaseUnicodeString(X86Context& ctx, Guest<UnicodeString> destination, Guest<UnicodeString> source, uint8_t allocate) {
    return change_case<to_upper>(ctx, destination, source, allocate);
}
NtStatus RtlDowncaseUnicodeString(X86Context& ctx, Guest<UnicodeString> destination, Guest<UnicodeString> source, uint8_t allocate) {
    return change_case<to_lower>(ctx, destination, source, allocate);
}
}  // namespace

void add_unicode_strings(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlInitUnicodeString);
    NUE_XBOX_EXPORT(e, RtlCreateUnicodeString);
    NUE_XBOX_EXPORT(e, RtlFreeUnicodeString);
    NUE_XBOX_EXPORT(e, RtlCopyUnicodeString);
    NUE_XBOX_EXPORT(e, RtlAppendUnicodeStringToString);
    NUE_XBOX_EXPORT(e, RtlAppendUnicodeToString);
    NUE_XBOX_EXPORT(e, RtlCompareUnicodeString);
    NUE_XBOX_EXPORT(e, RtlEqualUnicodeString);
    NUE_XBOX_EXPORT(e, RtlUpcaseUnicodeString);
    NUE_XBOX_EXPORT(e, RtlDowncaseUnicodeString);
}

}  // namespace nue::legacy::xbox::system::rtl
