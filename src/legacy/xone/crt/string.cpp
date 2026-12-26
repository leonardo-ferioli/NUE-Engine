// Text and memory in the "C" locale: only ASCII letters have two cases.
#include "crt/crt.hpp"

#include <iterator>

namespace nue::legacy::xone::crt {
namespace {
template <class C> uint32_t code(C c) { if constexpr (sizeof(C) == 1) return uint8_t(c); else return uint16_t(c); }
template <class C> uint64_t length(const C* s) { uint64_t n = 0; while (s[n]) ++n; return n; }
template <class C> uint64_t length_within(const C* s, uint64_t limit) { uint64_t n = 0; while (n < limit && s[n]) ++n; return n; }
uint32_t lower(uint32_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

// ---- comparing
template <class C> int compare(const C* a, const C* b, uint64_t n) {
    for (; n; ++a, ++b, --n) { if (code(*a) != code(*b)) return code(*a) < code(*b) ? -1 : 1; if (!*a) break; }
    return 0;
}
template <class C> int compare_ignoring_case(X64Context& c, const C* a, const C* b, uint64_t n) {
    if (!n) return 0;
    if (!a || !b) return invalid_parameter(c, "_stricmp"), 0x7FFFFFFF;
    for (; n; ++a, ++b, --n) { const uint32_t x = lower(code(*a)), y = lower(code(*b)); if (x != y || !x) return int(x) - int(y); }
    return 0;
}
int strcmp_(const char* a, const char* b) { return compare(a, b, ~0ull); }
int strncmp_(const char* a, const char* b, uint64_t n) { return compare(a, b, n); }
int wcscmp_(const char16_t* a, const char16_t* b) { return compare(a, b, ~0ull); }
int wcsncmp_(const char16_t* a, const char16_t* b, uint64_t n) { for (; n; ++a, ++b, --n) if (*a != *b || !*a) return int(*a) - int(*b); return 0; }
template <class C> int stricmp_(X64Context& c, const C* a, const C* b) { return compare_ignoring_case(c, a, b, ~0ull); }
int memcmp_(const uint8_t* a, const uint8_t* b, uint64_t n) { const int r = std::memcmp(a, b, size_t(n)); return r < 0 ? -1 : r > 0; }

// ---- searching
template <class C> const C* find(const C* s, int32_t c) { for (;; ++s) { if (*s == C(c)) return s; if (!*s) return nullptr; } }
template <class C> const C* find_last(const C* s, int32_t c) { const C* r = nullptr; for (;; ++s) { if (*s == C(c)) r = s; if (!*s) return r; } }
template <class C> const C* find_text(const C* s, const C* what) {
    if (!*what) return s;
    for (; *s; ++s) if (*s == *what) { const C *a = s, *b = what; while (*b && *a == *b) ++a, ++b; if (!*b) return s; }
    return nullptr;
}
const void* memchr_(const void* p, int32_t c, uint64_t n) { return n ? std::memchr(p, c, size_t(n)) : nullptr; }
template <class C> uint64_t strlen_(const C* s) { return length(s); }

// ---- copying
void* memcpy_(void* d, const void* s, uint64_t n) { return std::memmove(d, s, size_t(n)); }              // the library's memcpy is its memmove
void* memset_(void* d, int32_t v, uint64_t n) { return std::memset(d, v, size_t(n)); }
int memcpy_s_(X64Context& c, void* d, uint64_t size, const void* s, uint64_t n) {
    if (!n) return 0;
    if (!d) return invalid_parameter(c, "memcpy_s"), EINVAL_;
    if (!s || size < n) { std::memset(d, 0, size_t(size)); const int e = s ? ERANGE_ : EINVAL_; invalid_parameter(c, "memcpy_s", e); return e; }
    std::memmove(d, s, size_t(n));
    return 0;
}
int memmove_s_(X64Context& c, void* d, uint64_t size, const void* s, uint64_t n) {
    if (!n) return 0;
    if (!d || !s) return invalid_parameter(c, "memmove_s"), EINVAL_;
    if (size < n) return invalid_parameter(c, "memmove_s", ERANGE_), ERANGE_;
    std::memmove(d, s, size_t(n));
    return 0;
}
char* strncpy_(char* d, const char* s, uint64_t n) { uint64_t i = 0; for (; i < n && s[i]; ++i) d[i] = s[i]; for (; i < n; ++i) d[i] = 0; return d; }

// The safe ones: `start` is where the text goes, after what a "cat" already has.
template <class C> int copy_safe(X64Context& c, C* d, uint64_t size, uint64_t start, const C* s, uint64_t count, const char* name) {
    if (!s) { d[0] = 0; return invalid_parameter(c, name), EINVAL_; }
    const uint64_t room = size - start, n = count == kTruncate ? length_within(s, room) : length_within(s, count);
    if (n < room) { std::memmove(d + start, s, size_t(n) * sizeof(C)); d[start + n] = 0; return 0; }
    if (count == kTruncate) { std::memmove(d + start, s, size_t(room - 1) * sizeof(C)); d[size - 1] = 0; return STRUNCATE_; }
    d[0] = 0;
    return invalid_parameter(c, name, ERANGE_), ERANGE_;
}
template <class C> int strcpy_s_(X64Context& c, C* d, uint64_t size, const C* s) {
    if (!d || !size) return invalid_parameter(c, "strcpy_s"), EINVAL_;
    return copy_safe(c, d, size, 0, s, kTruncate - 1, "strcpy_s");
}
template <class C> int strncpy_s_(X64Context& c, C* d, uint64_t size, const C* s, uint64_t count) {
    if (!count && !d && !size) return 0;
    if (!d || !size) return invalid_parameter(c, "strncpy_s"), EINVAL_;
    if (!count) { d[0] = 0; return 0; }
    return copy_safe(c, d, size, 0, s, count, "strncpy_s");
}
template <class C> int strcat_s_(X64Context& c, C* d, uint64_t size, const C* s) {
    if (!d || !size) return invalid_parameter(c, "strcat_s"), EINVAL_;
    if (!s) { d[0] = 0; return invalid_parameter(c, "strcat_s"), EINVAL_; }
    const uint64_t start = length_within(d, size);
    if (start == size) { d[0] = 0; return invalid_parameter(c, "strcat_s"), EINVAL_; }
    return copy_safe(c, d, size, start, s, kTruncate - 1, "strcat_s");
}
template <class C> int strncat_s_(X64Context& c, C* d, uint64_t size, const C* s, uint64_t count) {
    if (!count && !d && !size) return 0;
    if (!d || !size) return invalid_parameter(c, "strncat_s"), EINVAL_;
    if (count && !s) { d[0] = 0; return invalid_parameter(c, "strncat_s"), EINVAL_; }
    const uint64_t start = length_within(d, size);
    if (start == size) { d[0] = 0; return invalid_parameter(c, "strncat_s"), EINVAL_; }
    return count ? copy_safe(c, d, size, start, s, count, "strncat_s") : 0;
}
int wcstombs_s_(X64Context& c, uint64_t* written, char* d, uint64_t size, const char16_t* s, uint64_t count) {
    if ((d == nullptr) != (size == 0)) return invalid_parameter(c, "wcstombs_s"), EINVAL_;
    if (written) *written = 0;
    if (!s) { if (d) d[0] = 0; return invalid_parameter(c, "wcstombs_s"), EINVAL_; }
    const uint64_t limit = count > size ? size : count;
    uint64_t n = 0;
    for (; (!d || n < limit) && s[n]; ++n) {
        if (s[n] > 0xFF) { if (d) d[0] = 0; error() = EILSEQ_; return EILSEQ_; }
        if (d) d[n] = char(s[n]);
    }
    int result = 0;
    if (d) {
        if (n >= size) {
            if (count != kTruncate) { d[0] = 0; return invalid_parameter(c, "wcstombs_s", ERANGE_), ERANGE_; }
            n = size - 1;
            result = STRUNCATE_;
        }
        d[n] = 0;
    }
    if (written) *written = n + 1;
    return result;
}

// ---- characters
enum : int { Upper = 1, Lower = 2, Digit = 4, Space = 8, Hex = 0x80 };
int isalpha_(int c) { return c >= 'A' && c <= 'Z' ? Upper : c >= 'a' && c <= 'z' ? Lower : 0; }
int isupper_(int c) { return c >= 'A' && c <= 'Z' ? Upper : 0; }
int islower_(int c) { return c >= 'a' && c <= 'z' ? Lower : 0; }
int isdigit_(int c) { return c >= '0' && c <= '9' ? Digit : 0; }
int isspace_(int c) { return c == ' ' || (c >= 9 && c <= 13) ? Space : 0; }
int isxdigit_(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') ? Hex : 0; }
int isalnum_(int c) { return isalpha_(c) | isdigit_(c); }
int iswspace_(char16_t c) { return isspace_(c) || c == 0xA0 || c == 0x1680 || c == 0x180E || (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000 ? Space : 0; }
int tolower_(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int toupper_(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
char16_t towlower_(char16_t c) { return char16_t(lower(c)); }
char16_t towupper_(char16_t c) { return c >= 'a' && c <= 'z' ? char16_t(c - 32) : c; }

// ---- paths
template <class C> struct Parts { const C *drive, *dir, *name, *ext, *end; };
Parts<char> split(const char* p) {
    Parts<char> r{p, p, p, p, p};
    if (p[0] && p[1] == ':') r.dir = p + 2;
    const char *last = nullptr, *dot = nullptr;
    for (r.end = r.dir; *r.end; ++r.end) { if (*r.end == '/' || *r.end == '\\') last = r.end + 1; else if (*r.end == '.') dot = r.end; }
    r.name = last ? last : r.dir;
    r.ext = dot && dot >= r.name ? dot : r.end;
    return r;
}
void splitpath_(const char* p, char* drive, char* dir, char* name, char* ext) {
    const Parts<char> r = split(p);
    const auto part = [](char* out, const char* a, const char* b, uint64_t limit) { if (out) { const uint64_t n = std::min<uint64_t>(uint64_t(b - a), limit - 1); std::memcpy(out, a, size_t(n)); out[n] = 0; } };
    part(drive, r.drive, r.dir, 3); part(dir, r.dir, r.name, 256); part(name, r.name, r.ext, 256); part(ext, r.ext, r.end, 256);
}
int splitpath_s_(X64Context& c, const char* p, char* drive, uint64_t drive_size, char* dir, uint64_t dir_size, char* name, uint64_t name_size, char* ext, uint64_t ext_size) {
    const auto clear = [&] { if (drive && drive_size) *drive = 0; if (dir && dir_size) *dir = 0; if (name && name_size) *name = 0; if (ext && ext_size) *ext = 0; };
    if (!p || !drive != !drive_size || !dir != !dir_size || !name != !name_size || !ext != !ext_size) { clear(); return invalid_parameter(c, "_splitpath_s"), EINVAL_; }
    const Parts<char> r = split(p);
    bool fits = true;
    const auto part = [&](char* out, uint64_t size, const char* a, const char* b) { if (!out) return; const uint64_t n = uint64_t(b - a); if (n >= size) { fits = false; return; } std::memcpy(out, a, size_t(n)); out[n] = 0; };
    part(drive, drive_size, r.drive, r.dir); part(dir, dir_size, r.dir, r.name); part(name, name_size, r.name, r.ext); part(ext, ext_size, r.ext, r.end);
    if (fits) return 0;
    clear();
    error() = ERANGE_;
    return ERANGE_;
}
std::string join(const char* drive, const char* dir, const char* name, const char* ext) {
    std::string r;
    if (drive && *drive) { r += *drive; r += ':'; }
    if (dir && *dir) { r += dir; if (r.back() != '/' && r.back() != '\\') r += '\\'; }
    if (name) r += name;
    if (ext && *ext) { if (*ext != '.') r += '.'; r += ext; }
    return r;
}
void makepath_(char* out, const char* drive, const char* dir, const char* name, const char* ext) { const std::string r = join(drive, dir, name, ext); std::memcpy(out, r.c_str(), r.size() + 1); }
int makepath_s_(X64Context& c, char* out, uint64_t size, const char* drive, const char* dir, const char* name, const char* ext) {
    if (!out || !size) return invalid_parameter(c, "_makepath_s"), EINVAL_;
    const std::string r = join(drive, dir, name, ext);
    if (r.size() >= size) { out[0] = 0; return invalid_parameter(c, "_makepath_s", ERANGE_), ERANGE_; }
    std::memcpy(out, r.c_str(), r.size() + 1);
    return 0;
}

// ---- sorting. Which of two equal elements comes first is seen by the title, so the method is the library's: the largest to the end while there are 8 or
// fewer, and otherwise in two parts around the median of the first, the middle and the last.
struct Sorter {
    X64Context& c; uint64_t size, compare;
    int order(uint8_t* a, uint8_t* b) { return call_guest<int>(c, compare, a, b); }
    void swap(uint8_t* a, uint8_t* b) { if (a != b) for (uint64_t i = 0; i < size; ++i) std::swap(a[i], b[i]); }
    void sort(uint8_t* low, uint8_t* high) {
        while (high > low) {
            if (uint64_t(high - low) / size + 1 <= 8) {
                for (; high > low; high -= size) {
                    uint8_t* most = low;
                    for (uint8_t* p = low + size; p <= high; p += size) if (order(p, most) > 0) most = p;
                    swap(most, high);
                }
                return;
            }
            uint8_t* middle = low + (uint64_t(high - low) / size + 1) / 2 * size;
            if (order(low, middle) > 0) swap(low, middle);
            if (order(low, high) > 0) swap(low, high);
            if (order(middle, high) > 0) swap(middle, high);
            uint8_t *left = low, *right = high;
            for (;;) {
                if (middle > left) do left += size; while (left < middle && order(left, middle) <= 0);
                if (middle <= left) do left += size; while (left <= high && order(left, middle) <= 0);
                do right -= size; while (right > middle && order(right, middle) > 0);
                if (right < left) break;
                swap(left, right);
                if (middle == right) middle = left;
            }
            right += size;
            if (middle < right) do right -= size; while (right > middle && order(right, middle) == 0);
            if (middle >= right) do right -= size; while (right > low && order(right, middle) == 0);
            if (right - low >= high - left) { sort(left, high); high = right; }        // the smaller part first
            else { sort(low, right); low = left; }
        }
    }
};
void qsort_(X64Context& c, uint8_t* base, uint64_t count, uint64_t size, uint64_t compare) {
    if ((!base && count) || !size || !compare) { invalid_parameter(c, "qsort"); return; }
    if (count >= 2) Sorter{c, size, compare}.sort(base, base + (count - 1) * size);
}
void* bsearch_(X64Context& c, const void* key, uint8_t* base, uint64_t count, uint64_t size, uint64_t compare) {
    if ((!base && count) || !size || !compare) { invalid_parameter(c, "bsearch"); return nullptr; }
    uint8_t *low = base, *high = base + (count - 1) * size;
    while (count && low <= high) {
        const uint64_t half = count >> 1;
        if (!half) return call_guest<int>(c, compare, key, low) ? nullptr : low;
        uint8_t* middle = low + (count & 1 ? half : half - 1) * size;
        const int r = call_guest<int>(c, compare, key, middle);
        if (!r) return middle;
        if (r < 0) { high = middle - size; count = count & 1 ? half : half - 1; }
        else { low = middle + size; count = half; }
    }
    return nullptr;
}

#define E1(name, function) NUE_CRT_AS(name, function, Done, "")
const Export kExports[] = {
    E1("strcmp", strcmp_), E1("strncmp", strncmp_), E1("wcscmp", wcscmp_), E1("wcsncmp", wcsncmp_), E1("_stricmp", stricmp_<char>), E1("_wcsicmp", stricmp_<char16_t>), E1("_strnicmp", compare_ignoring_case<char>),
    E1("_wcsnicmp", compare_ignoring_case<char16_t>), E1("memcmp", memcmp_), E1("strchr", find<char>), E1("wcschr", find<char16_t>), E1("strrchr", find_last<char>), E1("wcsrchr", find_last<char16_t>),
    E1("strstr", find_text<char>), E1("wcsstr", find_text<char16_t>), E1("memchr", memchr_), E1("strlen", strlen_<char>), E1("wcslen", strlen_<char16_t>), E1("memcpy", memcpy_), E1("memmove", memcpy_), E1("memset", memset_),
    E1("memcpy_s", memcpy_s_), E1("memmove_s", memmove_s_), E1("strncpy", strncpy_), E1("strcpy_s", strcpy_s_<char>), E1("wcscpy_s", strcpy_s_<char16_t>), E1("strncpy_s", strncpy_s_<char>), E1("wcsncpy_s", strncpy_s_<char16_t>),
    E1("strcat_s", strcat_s_<char>), E1("wcscat_s", strcat_s_<char16_t>), E1("strncat_s", strncat_s_<char>), E1("wcsncat_s", strncat_s_<char16_t>), E1("wcstombs_s", wcstombs_s_),
    E1("isalpha", isalpha_), E1("isupper", isupper_), E1("islower", islower_), E1("isdigit", isdigit_), E1("isspace", isspace_), E1("isxdigit", isxdigit_), E1("isalnum", isalnum_), E1("iswspace", iswspace_),
    E1("tolower", tolower_), E1("toupper", toupper_), E1("towlower", towlower_), E1("towupper", towupper_),
    E1("_splitpath", splitpath_), E1("_splitpath_s", splitpath_s_), E1("_makepath", makepath_), E1("_makepath_s", makepath_s_), E1("qsort", qsort_), E1("bsearch", bsearch_),
};
}  // namespace
void add_string() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
