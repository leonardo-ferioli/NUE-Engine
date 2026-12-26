// HSTRING. The header has the layout of the public winstring.h's HSTRING_HEADER, because a title keeps those of "string references" in its own stack.
#include "com/com_internal.hpp"
#include "kernel/kernel.hpp"

#include <iterator>

namespace nue::legacy::xone {
struct HStringHeader { uint32_t flags, length, unused[2]; const char16_t* text; };
static_assert(sizeof(HStringHeader) == 24);
namespace {
constexpr uint32_t kReference = 1;                              // the text belongs to the caller
struct Owned { HStringHeader header; std::atomic<int32_t> references; uint32_t pad; char16_t text[1]; };
static_assert(offsetof(Owned, text) == 32);

HString create(const char16_t* text, size_t n) {
    if (!n) return nullptr;
    auto* s = static_cast<Owned*>(::operator new(offsetof(Owned, text) + (n + 1) * 2));
    s->header = {0, uint32_t(n), {}, s->text};
    new (&s->references) std::atomic<int32_t>(1);
    std::memcpy(s->text, text, n * 2);
    s->text[n] = 0;
    return &s->header;
}
constexpr HResult kNullString = E_Pointer;

HResult WindowsCreateString(const char16_t* text, uint32_t n, HString* out) {
    if (!out) return E_InvalidArg;
    *out = nullptr;
    if (n && !text) return kNullString;
    *out = create(text, n);
    return S_Ok;
}
HResult WindowsCreateStringReference(const char16_t* text, uint32_t n, HStringHeader* header, HString* out) {
    if (!out || !header) return E_InvalidArg;
    *out = nullptr;
    if (n && !text) return kNullString;
    if (text && text[n]) return int32_t(0x80000017);            // E_STRING_NOT_NULL_TERMINATED
    if (!n) return S_Ok;
    *header = {kReference, n, {}, text};
    *out = header;
    return S_Ok;
}
HResult WindowsDeleteString(HString s) { drop_string(s); return S_Ok; }
HResult WindowsDuplicateString(HString s, HString* out) { if (!out) return E_InvalidArg; *out = share_string(s); return S_Ok; }
uint32_t WindowsGetStringLen(HString s) { return s ? s->length : 0; }
const char16_t* WindowsGetStringRawBuffer(HString s, uint32_t* n) { if (n) *n = s ? s->length : 0; return s ? s->text : u""; }
int32_t WindowsIsStringEmpty(HString s) { return !s || !s->length; }
HResult WindowsCompareStringOrdinal(HString a, HString b, int32_t* out) {
    if (!out) return E_InvalidArg;
    const auto x = view(a), y = view(b);
    int r = 0;
    for (size_t i = 0; !r; ++i) {
        if (i == x.size() || i == y.size()) { r = x.size() == y.size() ? 0 : x.size() < y.size() ? -1 : 1; break; }
        r = x[i] == y[i] ? 0 : x[i] < y[i] ? -1 : 1;
    }
    *out = r;
    return S_Ok;
}
HResult WindowsConcatString(HString a, HString b, HString* out) {
    if (!out) return E_InvalidArg;
    std::u16string s(view(a));
    s += view(b);
    *out = make_string(s);
    return S_Ok;
}
const Export kExports[] = {
    NUE_XONE_EXPORT("combase.dll", WindowsCreateString), NUE_XONE_EXPORT("combase.dll", WindowsCreateStringReference), NUE_XONE_EXPORT("combase.dll", WindowsDeleteString), NUE_XONE_EXPORT("combase.dll", WindowsDuplicateString),
    NUE_XONE_EXPORT("combase.dll", WindowsGetStringLen), NUE_XONE_EXPORT("combase.dll", WindowsGetStringRawBuffer), NUE_XONE_EXPORT("combase.dll", WindowsIsStringEmpty), NUE_XONE_EXPORT("combase.dll", WindowsCompareStringOrdinal),
    NUE_XONE_EXPORT("combase.dll", WindowsConcatString),
};
}  // namespace

HString make_string(std::u16string_view text) { return create(text.data(), text.size()); }
HString make_string(std::string_view text) { return make_string(kernel::utf16(text.data(), text.size())); }
HString share_string(HString s) {
    if (!s) return nullptr;
    if (s->flags & kReference) return create(s->text, s->length);
    reinterpret_cast<Owned*>(s)->references.fetch_add(1, std::memory_order_relaxed);
    return s;
}
void drop_string(HString s) {
    if (!s || (s->flags & kReference)) return;
    if (reinterpret_cast<Owned*>(s)->references.fetch_sub(1, std::memory_order_acq_rel) == 1) ::operator delete(s);
}
std::u16string_view view(HString s) { return s ? std::u16string_view(s->text, s->length) : std::u16string_view(); }
std::string text_of(HString s) { return s ? kernel::utf8(s->text, s->length) : std::string(); }

void com::add_strings() { add_library("combase.dll", kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone
