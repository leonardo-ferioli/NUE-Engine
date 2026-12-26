// std::locale and the facets a program finds in the "C" locale: ctype and codecvt. A program may put facets of its own in a copy of the locale.
#include "stl/stl.hpp"

#include <algorithm>
#include <iterator>
#include <mutex>

namespace nue::legacy::xone::stl {
namespace {
// ---- facets
Facet* construct_facet(Facet* f, uint64_t references);
void increase(Facet* f) { f->references.fetch_add(1, std::memory_order_relaxed); }
Facet* decrease(Facet* f) { return f->references.fetch_sub(1, std::memory_order_acq_rel) == 1 ? f : nullptr; }       // the caller destroys what it gets
Facet* remove_facet(Facet* f, uint32_t flags) { if (flags & 1) crt::release(f); return f; }
void let_go(X64Context& c, Facet* f) { if (f) if (void* last = call_method<void*>(c, f, 2)) call_method<void*>(c, last, 0, 1u); }

// ---- the masks of ctype<char>, and what they are of a wide character
constexpr int32_t kUpperCase = 1, kLowerCase = 2, kDigit = 4, kSpace = 8, kPunctuation = 16, kControl = 32, kBlank = 64, kHexDigit = 128, kLetter = 256;
int32_t mask_of(uint32_t ch) {
    if (ch < 0x20 || ch == 0x7F) return kControl | (ch >= 9 && ch <= 13 ? kSpace : 0);
    if (ch == ' ') return kSpace | kBlank;
    if (ch >= '0' && ch <= '9') return kDigit | kHexDigit;
    const bool upper = ch >= 'A' && ch <= 'Z', lower = ch >= 'a' && ch <= 'z';
    if (upper || lower) return (upper ? kUpperCase : kLowerCase) | ((ch | 32) <= 'f' ? kHexDigit : 0);
    return ch < 0x7F ? kPunctuation : 0;
}
// The other case of a wide letter beyond Latin-1 (within it, the "C" locale changes only ASCII): `large` says which of the two `ch` is.
char16_t other_case(char16_t ch, bool& large) {
    const auto pair = [&](bool even_is_large) { large = ((ch & 1) == 0) == even_is_large; return char16_t(even_is_large ? ch ^ 1 : large ? ch + 1 : ch - 1); };
    large = false;
    if (ch == 0x130 || ch == 0x131 || ch == 0x138 || ch == 0x149 || ch == 0x17F) return large = ch == 0x130, ch;
    if (ch == 0x178) return large = true, char16_t(0xFF);
    if (ch >= 0x100 && ch < 0x180) return pair(!((ch >= 0x139 && ch <= 0x148) || ch >= 0x179));
    if (ch == 0x3B0 || ch == 0x3C2) return ch;
    if (ch == 0x386 || ch == 0x3AC) return large = ch == 0x386, char16_t(ch ^ 0x386 ^ 0x3AC);
    if (ch >= 0x388 && ch <= 0x38A) return large = true, char16_t(ch + 0x25);
    if (ch >= 0x3AD && ch <= 0x3AF) return char16_t(ch - 0x25);
    if (ch >= 0x391 && ch <= 0x3AB && ch != 0x3A2) return large = true, char16_t(ch + 0x20);
    if (ch >= 0x3B1 && ch <= 0x3CB) return char16_t(ch - 0x20);
    if (ch >= 0x410 && ch < 0x430) return large = true, char16_t(ch + 0x20);
    if (ch >= 0x430 && ch < 0x450) return char16_t(ch - 0x20);
    if (ch >= 0x400 && ch < 0x410) return large = true, char16_t(ch + 0x50);
    if (ch >= 0x450 && ch < 0x460) return char16_t(ch - 0x50);
    return 0;
}
int32_t wide_mask(char16_t ch) {                                // the classes of Unicode for the first characters, which is what programs ask about
    if (ch < 0x80) { const int32_t m = mask_of(ch); return m | (ch == 9 ? kBlank : 0) | (m & (kUpperCase | kLowerCase) ? kLetter : 0); }
    if (ch < 0xA0) return kControl | (ch == 0x85 ? kSpace : 0);
    if (ch == 0xA0) return kSpace | kBlank;
    if (ch == 0xAA || ch == 0xBA || ch == 0xB5) return kLetter | kLowerCase | kPunctuation;
    if (ch == 0xAD) return kPunctuation | kControl;
    if (ch < 0xC0) return ch == 0xB2 || ch == 0xB3 || ch == 0xB9 ? kDigit | kPunctuation : kPunctuation;
    if (ch == 0xD7 || ch == 0xF7) return kPunctuation;
    if (ch < 0x100) return kLetter | (ch < 0xDF ? kUpperCase : kLowerCase);
    if (bool large; other_case(ch, large)) return kLetter | (large ? kUpperCase : kLowerCase);
    if (ch == 0x1680 || ch == 0x180E || (ch >= 0x2000 && ch <= 0x200A) || ch == 0x202F || ch == 0x205F || ch == 0x3000) return kSpace | kBlank;
    if (ch == 0x2028 || ch == 0x2029) return kSpace;
    if ((ch >= 0x370 && ch < 0x530 && ch != 0x3A2) || (ch >= 0x3041 && ch <= 0x30FF) || (ch >= 0x4E00 && ch <= 0x9FFF) || (ch >= 0xAC00 && ch <= 0xD7A3) || (ch < 0x250)) return kLetter;
    return ch >= 0x2010 && ch < 0x2070 ? kPunctuation : 0;
}
template <class C> C lower(C ch) {
    if constexpr (sizeof(C) == 2) if (ch >= 0x100) { bool large; const C other = other_case(ch, large); return large ? other : ch; }
    return ch >= 'A' && ch <= 'Z' ? C(ch + 32) : ch;
}
template <class C> C upper(C ch) {
    if constexpr (sizeof(C) == 2) if (ch >= 0x100) { bool large; const C other = other_case(ch, large); return other && !large ? other : ch; }
    return ch >= 'a' && ch <= 'z' ? C(ch - 32) : ch;
}

struct Conversion { uint32_t page, bytes; int32_t is_c; uint8_t lead[32]; };                     // _Cvtvec
struct CharType : Facet { Classification classes; };                             // ctype<char>
struct WideType : Facet { Classification classes; Conversion conversion; };      // ctype<wchar_t>
struct Codec : Facet { Conversion conversion; };                                 // codecvt<wchar_t, char, int>
static_assert(sizeof(CharType) == 0x30 && sizeof(WideType) == 0x60 && sizeof(Codec) == 0x40);
constexpr Conversion kConversion{0, 1, 1, {}};

template <class C, C (*Change)(C)> C change(Facet*, C ch) { return Change(ch); }
template <class C, C (*Change)(C)> const C* change_all(Facet*, C* from, const C* end) { for (; from != end; ++from) *from = Change(*from); return end; }
template <class C> C widen(Facet*, char ch) { return C(uint8_t(ch)); }
template <class C> const char* widen_all(Facet*, const char* from, const char* end, C* out) { for (; from != end; ++from, ++out) *out = C(uint8_t(*from)); return end; }
template <class C> char narrow(Facet*, C ch, char otherwise) { return sizeof(C) == 1 || uint16_t(ch) < 256 ? char(ch) : otherwise; }
template <class C> const C* narrow_all(Facet*, const C* from, const C* end, char otherwise, char* out) { for (; from != end; ++from, ++out) *out = narrow<C>(nullptr, *from, otherwise); return end; }
bool is_wide(Facet*, int16_t mask, char16_t ch) { return (wide_mask(ch) & mask) != 0; }
const char16_t* is_wide_all(Facet*, const char16_t* from, const char16_t* end, int16_t* out) { for (; from != end; ++from, ++out) *out = int16_t(wide_mask(*from) | 0x200); return end; }        // 0x200: Unicode has it
template <bool Wanted> const char16_t* scan(Facet*, int16_t mask, const char16_t* from, const char16_t* end) { while (from != end && ((wide_mask(*from) & mask) != 0) != Wanted) ++from; return from; }

enum : int32_t { kOk, kPartial, kError, kNothingToDo };
int32_t one(Facet*) { return 1; }
bool no(Facet*) { return false; }
int32_t zero(Facet*) { return 0; }
int32_t five(Facet*) { return 5; }
// Partial only when there was no room at all.
int32_t to_wide(Facet*, int32_t*, const char* from, const char* end, const char** left, char16_t* out, char16_t* out_end, char16_t** out_left) {
    const int32_t r = from == end || out != out_end ? kOk : kPartial;
    for (; from != end && out != out_end; ++from, ++out) *out = char16_t(uint8_t(*from));
    *left = from; *out_left = out;
    return r;
}
int32_t to_bytes(Facet*, int32_t*, const char16_t* from, const char16_t* end, const char16_t** left, char* out, char* out_end, char** out_left) {
    int32_t r = from == end || out != out_end ? kOk : kPartial;
    for (; from != end && out != out_end; ++from, ++out) { if (*from > 255) { r = kError; break; } *out = char(*from); }
    *left = from; *out_left = out;
    return r;
}
int32_t unshift(Facet*, int32_t*, char* out, char*, char** left) { *left = out; return kOk; }
int32_t length(Facet*, const int32_t*, const char* from, const char* end, uint64_t characters) { return int32_t(std::min<uint64_t>(uint64_t(end - from), characters)); }

template <class T> Facet* remove(T* f, uint32_t flags) { if (flags & 1) crt::release(f); return f; }
#define BASE(f) host<&f>("std::locale::facet::~facet"), host<&increase>("std::locale::facet::_Incref"), host<&decrease>("std::locale::facet::_Decref")
constexpr cxx::BaseAt kFacet{".?AVfacet@locale@std@@", 0}, kFacetBase{".?AV_Facet_base@std@@", 0}, kTypeBase{".?AUctype_base@std@@", 0}, kCodecBase{".?AVcodecvt_base@std@@", 0};
const uint64_t* facet_table() { static const uint64_t* t = cxx::functions(cxx::locator({kFacet, kFacetBase}), {BASE(remove_facet)}); return t; }
const uint64_t* facet_base_table() { static const uint64_t* t = cxx::functions(cxx::locator({kFacetBase}), {BASE(remove_facet)}); return t; }
const uint64_t* codec_base_table() {
    static const uint64_t* t = cxx::functions(cxx::locator({kCodecBase, kFacet, kFacetBase}), {BASE(remove_facet), host<&no>("codecvt_base::do_always_noconv"), host<&one>("codecvt_base::do_max_length"), host<&one>("codecvt_base::do_encoding")});
    return t;
}
const uint64_t* codec_table() {
    static const uint64_t* t = cxx::functions(cxx::locator({{".?AV?$codecvt@_WDH@std@@", 0}, kCodecBase, kFacet, kFacetBase}),
        {BASE(remove_facet), host<&no>("codecvt::do_always_noconv"), host<&five>("codecvt::do_max_length"), host<&zero>("codecvt::do_encoding"), host<&to_wide>("codecvt::do_in"), host<&to_bytes>("codecvt::do_out"),
         host<&unshift>("codecvt::do_unshift"), host<&length>("codecvt::do_length")});
    return t;
}
const uint64_t* char_table() {
    static const uint64_t* t = cxx::functions(cxx::locator({{".?AV?$ctype@D@std@@", 0}, kTypeBase, kFacet, kFacetBase}),
        {BASE(remove_facet), host<&change_all<char, lower<char>>>("ctype<char>::do_tolower"), host<&change<char, lower<char>>>("ctype<char>::do_tolower"), host<&change_all<char, upper<char>>>("ctype<char>::do_toupper"),
         host<&change<char, upper<char>>>("ctype<char>::do_toupper"), host<&widen_all<char>>("ctype<char>::do_widen"), host<&widen<char>>("ctype<char>::do_widen"), host<&narrow_all<char>>("ctype<char>::do_narrow"),
         host<&narrow<char>>("ctype<char>::do_narrow")});
    return t;
}
const uint64_t* wide_table() {
    using W = char16_t;
    static const uint64_t* t = cxx::functions(cxx::locator({{".?AV?$ctype@_W@std@@", 0}, kTypeBase, kFacet, kFacetBase}),
        {BASE(remove_facet), host<&is_wide_all>("ctype<wchar_t>::do_is"), host<&is_wide>("ctype<wchar_t>::do_is"), host<&scan<true>>("ctype<wchar_t>::do_scan_is"), host<&scan<false>>("ctype<wchar_t>::do_scan_not"),
         host<&change_all<W, lower<W>>>("ctype<wchar_t>::do_tolower"), host<&change<W, lower<W>>>("ctype<wchar_t>::do_tolower"), host<&change_all<W, upper<W>>>("ctype<wchar_t>::do_toupper"),
         host<&change<W, upper<W>>>("ctype<wchar_t>::do_toupper"), host<&widen_all<W>>("ctype<wchar_t>::do_widen"), host<&widen<W>>("ctype<wchar_t>::do_widen"), host<&narrow_all<W>>("ctype<wchar_t>::do_narrow"),
         host<&narrow<W>>("ctype<wchar_t>::do_narrow")});
    return t;
}
Facet* construct_facet(Facet* f, uint64_t references) { f->vtable = facet_table(); f->references.store(uint32_t(references), std::memory_order_relaxed); return f; }
Facet* construct_codec(Codec* f, uint64_t references) { construct_facet(f, references); f->vtable = codec_table(); f->conversion = kConversion; return f; }

template <class T> T* allocate_facet() { return static_cast<T*>(crt::allocate(sizeof(T))); }
Facet* new_codec() { return construct_codec(allocate_facet<Codec>(), 0); }
Facet* new_char_type() { auto* f = allocate_facet<CharType>(); construct_facet(f, 0); f->vtable = char_table(); f->classes = {0, character_table(), 0, nullptr}; return f; }
Facet* new_wide_type() { auto* f = allocate_facet<WideType>(); construct_facet(f, 0); f->vtable = wide_table(); f->classes = {0, character_table(), 0, nullptr}; f->conversion = kConversion; return f; }
// What use_facet calls when the locale does not have it: makes one, and says the category (LC_CTYPE).
template <Facet* (*Make)()> uint64_t make_facet(Facet** out, const Locale*) { if (out && !*out) *out = Make(); return 2; }

// The program's calls to the public functions go to the virtual ones, which a class of its own may have replaced.
template <unsigned Slot, class R, class... A> R forward(X64Context& c, Facet* f, A... a) { return call_method<R>(c, f, Slot, a...); }
int32_t out(X64Context& c, Facet* f, int32_t* state, const char16_t* from, const char16_t* end, const char16_t** left, char* to, char* to_end, char** to_left) {
    return call_method<int32_t>(c, f, 7, state, from, end, left, to, to_end, to_left);
}

// ---- identifiers: each facet class has one, a number given the first time it is used
struct Id { uint64_t value; };
Id g_codec_id, g_collate_id, g_wide_collate_id, g_char_id, g_wide_id;
uint64_t id_value(Id* id) {
    static std::mutex mutex;
    static uint64_t last = 0;
    std::lock_guard lock(mutex);
    if (!id->value) id->value = ++last;
    return id->value;
}

// ---- the locale itself
Implementation* new_implementation(const Implementation* from);
void destroy_implementation(X64Context& c, Implementation* l) {
    for (uint64_t i = 0; i < l->count; ++i) let_go(c, l->facets[i]);
    crt::release(l->facets);
    crt::release(l->name.pointer);
    l->facets = nullptr; l->count = 0; l->name.pointer = nullptr;
}
Implementation* remove_implementation(X64Context& c, Implementation* l, uint32_t flags) { destroy_implementation(c, l); if (flags & 1) crt::release(l); return l; }
const uint64_t* implementation_table() { static const uint64_t* t = cxx::functions(cxx::locator({{".?AV_Locimp@locale@std@@", 0}, kFacet, kFacetBase}), {BASE(remove_implementation)}); return t; }
Implementation* new_implementation(const Implementation* from) {
    auto* l = static_cast<Implementation*>(crt::allocate(sizeof(Implementation)));
    std::memset(static_cast<void*>(l), 0, sizeof *l);
    construct_facet(l, 1);
    l->vtable = implementation_table();
    l->categories = from ? from->categories : 0x3F;
    l->transparent = from && from->transparent;
    set_text(l->name, from ? from->name.pointer : "C");
    if (from && from->count) {
        l->facets = static_cast<Facet**>(crt::allocate(from->count * 8));
        l->count = from->count;
        for (uint64_t i = 0; i < l->count; ++i) if ((l->facets[i] = from->facets[i])) call_method<void>(current(), l->facets[i], 1);
    }
    return l;
}
Implementation* copy_implementation(const Implementation* from) { return new_implementation(from); }
void add_facet(X64Context& c, Implementation* l, Facet* f, uint64_t id) {
    call_method<void>(c, f, 1);
    if (id >= l->count) {
        const uint64_t count = std::max<uint64_t>(id + 1, 40);
        auto** more = static_cast<Facet**>(crt::allocate(count * 8));
        std::memset(more, 0, size_t(count * 8));
        if (l->count) std::memcpy(more, l->facets, size_t(l->count * 8));
        crt::release(std::exchange(l->facets, more));
        l->count = count;
    }
    let_go(c, std::exchange(l->facets[id], f));
}
Implementation* initialize(bool more) { Implementation* l = global_locale(); if (more) hold(l); return l; }

// _Locinfo: the names of the system's locale while facets are made from it. There is one, "C".
struct Information { int32_t lock, unused; Text days, months; struct { char16_t* pointer; char16_t none; } wide_days, wide_months; Text old_name, new_name; };
static_assert(sizeof(Information) == 0x68);
Information* construct_information(Information* i, const char* name) {
    *i = {};
    set_text(i->old_name, "C");
    set_text(i->new_name, name && *name ? name : "C");
    return i;
}
void destroy_information(Information* i) { for (Text* t : {&i->days, &i->months, &i->old_name, &i->new_name}) set_text(*t, nullptr); }
Text* assign(Text* t, const char* text) { if (t->pointer != text) set_text(*t, text); return t; }

#define CTYPE_D "@?$ctype@D@std@@"
#define CTYPE_W "@?$ctype@_W@std@@"
const Export kExports[] = {
    NUE_STL("??0facet@locale@std@@IEAA@_K@Z", construct_facet), NUE_STL("?_Incref@facet@locale@std@@UEAAXXZ", increase), NUE_STL("?_Decref@facet@locale@std@@UEAAPEAV_Facet_base@3@XZ", decrease),
    NUE_STL("??0?$codecvt@_WDH@std@@QEAA@_K@Z", construct_codec), NUE_STL("?out@?$codecvt@_WDH@std@@QEBAHAEAHPEB_W1AEAPEB_WPEAD3AEAPEAD@Z", out),
    NUE_STL_DATA("??_7facet@locale@std@@6B@", facet_table()), NUE_STL_DATA("??_7_Facet_base@std@@6B@", facet_base_table()), NUE_STL_DATA("??_7codecvt_base@std@@6B@", codec_base_table()), NUE_STL_DATA("??_7?$codecvt@_WDH@std@@6B@", codec_table()),
    NUE_STL("?_Getcat@?$codecvt@_WDH@std@@SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", make_facet<new_codec>), NUE_STL("?_Getcat" CTYPE_D "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", make_facet<new_char_type>),
    NUE_STL("?_Getcat" CTYPE_W "SA_KPEAPEBVfacet@locale@2@PEBV42@@Z", make_facet<new_wide_type>),
    NUE_STL_DATA("?id@?$codecvt@_WDH@std@@2V0locale@2@A", &g_codec_id), NUE_STL_DATA("?id@?$collate@D@std@@2V0locale@2@A", &g_collate_id), NUE_STL_DATA("?id@?$collate@_W@std@@2V0locale@2@A", &g_wide_collate_id),
    NUE_STL_DATA("?id" CTYPE_D "2V0locale@2@A", &g_char_id), NUE_STL_DATA("?id" CTYPE_W "2V0locale@2@A", &g_wide_id), NUE_STL("??Bid@locale@std@@QEAA_KXZ", id_value),
    {"?tolower" CTYPE_D "QEBADD@Z", 0, [] { return host<&forward<4, char, char>>("ctype<char>::tolower"); }, Status::Done, ""},
    {"?tolower" CTYPE_D "QEBAPEBDPEADPEBD@Z", 0, [] { return host<&forward<3, const char*, char*, const char*>>("ctype<char>::tolower"); }, Status::Done, ""},
    {"?tolower" CTYPE_W "QEBA_W_W@Z", 0, [] { return host<&forward<8, char16_t, char16_t>>("ctype<wchar_t>::tolower"); }, Status::Done, ""},
    {"?tolower" CTYPE_W "QEBAPEB_WPEA_WPEB_W@Z", 0, [] { return host<&forward<7, const char16_t*, char16_t*, const char16_t*>>("ctype<wchar_t>::tolower"); }, Status::Done, ""},
    {"?widen" CTYPE_W "QEBA_WD@Z", 0, [] { return host<&forward<12, char16_t, char>>("ctype<wchar_t>::widen"); }, Status::Done, ""},
    {"?is" CTYPE_W "QEBA_NF_W@Z", 0, [] { return host<&forward<4, bool, int16_t, char16_t>>("ctype<wchar_t>::is"); }, Status::Done, "beyond Latin, Greek and Cyrillic, only spaces and the letters of the main scripts"},
    NUE_STL("?_Init@locale@std@@CAPEAV_Locimp@12@_N@Z", initialize), NUE_STL("?_Getgloballocale@locale@std@@CAPEAV_Locimp@12@XZ", global_locale), NUE_STL("?_New_Locimp@_Locimp@locale@std@@CAPEAV123@AEBV123@@Z", copy_implementation),
    NUE_STL("?_Locimp_Addfac@_Locimp@locale@std@@CAXPEAV123@PEAVfacet@23@_K@Z", add_facet), NUE_STL_AS("??0_Locinfo@std@@QEAA@PEBD@Z", construct_information, Done, "every name means \"C\""), NUE_STL("??1_Locinfo@std@@QEAA@XZ", destroy_information),
    NUE_STL("??4?$_Yarn@D@std@@QEAAAEAV01@PEBD@Z", assign),
};
}  // namespace

const int16_t* character_table() {
    static const int16_t* table = [] { auto* t = new int16_t[257]{}; for (uint32_t i = 0; i < 256; ++i) t[i + 1] = int16_t(mask_of(i)); return t + 1; }();       // [-1]: the end of a file
    return table;
}
void set_text(Text& t, const char* text) {
    crt::release(std::exchange(t.pointer, nullptr));
    if (!text) return;
    const size_t n = std::strlen(text) + 1;
    t.pointer = static_cast<char*>(crt::allocate(n));
    std::memcpy(t.pointer, text, n);
}
Implementation* global_locale() { static Implementation* l = new_implementation(nullptr); return l; }
void hold(Implementation* l) { increase(l); }
void drop(X64Context& c, Implementation* l) { let_go(c, l); }
void add_locale() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
