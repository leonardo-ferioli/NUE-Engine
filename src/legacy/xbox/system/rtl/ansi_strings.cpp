// Counted strings of 8-bit characters. Length counts no zero at the end, and there may be none; MaximumLength is the room behind Buffer.
#include "rtl/rtl.hpp"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::rtl {
namespace {

// Both lengths have 16 bits: a text of 64 KiB or more leaves what is over.
void RtlInitAnsiString(X86Context& ctx, Guest<AnsiString> string, uint32_t text) {
    Kernel& k = Kernel::of(ctx);
    const size_t length = text ? std::strlen(k.ptr<char>(text)) : 0;
    *k.ptr(string) = {uint16_t(length), uint16_t(text ? length + 1 : 0), text};
}
void RtlFreeAnsiString(X86Context& ctx, Guest<AnsiString> string) {
    Kernel& k = Kernel::of(ctx);
    AnsiString& s = *k.ptr(string);
    if (s.Buffer) k.free(s.Buffer);
    s = {};
}

// As much as there is room for, and no zero after it.
void RtlCopyString(X86Context& ctx, Guest<AnsiString> destination, Guest<AnsiString> source) {
    Kernel& k = Kernel::of(ctx);
    AnsiString& d = *k.ptr(destination);
    if (!source) { d.Length = 0; return; }
    const AnsiString s = *k.ptr(source);
    const uint16_t n = std::min(s.Length, d.MaximumLength);
    std::memmove(k.ptr<uint8_t>(d.Buffer), k.ptr<uint8_t>(s.Buffer), n);
    d.Length = n;
}
// All of it or nothing.
NtStatus RtlAppendStringToString(X86Context& ctx, Guest<AnsiString> destination, Guest<AnsiString> source) {
    Kernel& k = Kernel::of(ctx);
    AnsiString& d = *k.ptr(destination);
    const AnsiString s = source ? *k.ptr(source) : AnsiString{};
    if (!s.Length) return kStatusSuccess;
    if (d.Length + s.Length > d.MaximumLength) return kStatusBufferTooSmall;
    std::memmove(k.ptr<uint8_t>(d.Buffer + d.Length), k.ptr<uint8_t>(s.Buffer), s.Length);
    d.Length = uint16_t(d.Length + s.Length);
    return kStatusSuccess;
}

// The distance of the first two characters that differ, else that of the lengths.
int32_t RtlCompareString(X86Context& ctx, Guest<AnsiString> first, Guest<AnsiString> second, uint8_t ignore_case) {
    Kernel& k = Kernel::of(ctx);
    const AnsiString a = *k.ptr(first), b = *k.ptr(second);
    const uint8_t *x = k.ptr<uint8_t>(a.Buffer), *y = k.ptr<uint8_t>(b.Buffer);
    for (uint32_t n = 0; n < std::min(a.Length, b.Length); ++n) {
        const uint8_t p = ignore_case ? to_upper(x[n]) : x[n], q = ignore_case ? to_upper(y[n]) : y[n];
        if (p != q) return p - q;
    }
    return a.Length - b.Length;
}
uint8_t RtlEqualString(X86Context& ctx, Guest<AnsiString> first, Guest<AnsiString> second, uint8_t ignore_case) {
    Kernel& k = Kernel::of(ctx);
    return k.ptr(first)->Length == k.ptr(second)->Length && RtlCompareString(ctx, first, second, ignore_case) == 0;
}

void RtlUpperString(X86Context& ctx, Guest<AnsiString> destination, Guest<AnsiString> source) {
    Kernel& k = Kernel::of(ctx);
    AnsiString& d = *k.ptr(destination);
    const AnsiString s = *k.ptr(source);
    const uint16_t n = std::min(s.Length, d.MaximumLength);
    uint8_t* const to = k.ptr<uint8_t>(d.Buffer);
    const uint8_t* const from = k.ptr<uint8_t>(s.Buffer);
    for (uint32_t i = 0; i < n; ++i) to[i] = to_upper(from[i]);
    d.Length = n;
}
}  // namespace

void add_ansi_strings(Exports& e) {
    NUE_XBOX_EXPORT(e, RtlInitAnsiString);
    NUE_XBOX_EXPORT(e, RtlFreeAnsiString);
    NUE_XBOX_EXPORT(e, RtlCopyString);
    NUE_XBOX_EXPORT(e, RtlAppendStringToString);
    NUE_XBOX_EXPORT(e, RtlCompareString);
    NUE_XBOX_EXPORT(e, RtlEqualString);
    NUE_XBOX_EXPORT(e, RtlUpperString);
}

}  // namespace nue::legacy::xbox::system::rtl
