// sscanf and its family.
#include "crt/crt.hpp"

#include <iterator>

namespace nue::legacy::xone::crt {
namespace {
template <class C> bool blank(C c) { return c == ' ' || (c >= 9 && c <= 13); }

template <class C> int scan(X64Context& c, const C* s, uint64_t limit, const C* f, VarArgs args, bool safe) {
    constexpr bool kWide = sizeof(C) == 2;
    if (!s || !f) return invalid_parameter(c, "sscanf"), -1;
    uint64_t length = 0;
    while (length < limit && s[length]) ++length;
    const C *const begin = s, *const end = s + length;
    int done = 0;
    bool tried = false;                                         // something was read or refused before the input ended
    const auto put_zero = [](uint8_t* out, bool two) { out[0] = 0; if (two) out[1] = 0; };
    while (*f) {
        if (blank(*f)) { while (blank(*f)) ++f; while (s < end && blank(*s)) ++s; continue; }
        if (*f != '%' || f[1] == '%') {
            if (*f == '%') ++f;
            if (s >= end) goto finished;
            if (*s != *f) return done;
            ++s; ++f;
            continue;
        }
        ++f;
        bool store = true, narrow = false, wide = false;
        if (*f == '*') { store = false; ++f; }
        int64_t width = -1;
        while (*f >= '0' && *f <= '9') { if (width < 0) width = 0; width = width * 10 + (*f++ - '0'); }
        if (width == 0) width = -1;
        int bytes = 4, real = 4;
        for (bool more = true; more;) {
            switch (*f) {
            case 'h': bytes = 2; narrow = true; ++f; break;
            case 'l': if (f[1] == 'l') { bytes = 8; f += 2; } else { wide = true; ++f; } real = 8; break;
            case 'L': real = 8; ++f; break;
            case 'w': wide = true; ++f; break;
            case 'I': if (f[1] == '6' && f[2] == '4') { bytes = 8; f += 3; } else if (f[1] == '3' && f[2] == '2') f += 3; else { bytes = 8; ++f; } break;
            default: more = false;
            }
        }
        const C type = *f;
        if (!type) return done;
        ++f;
        const auto room = [&](const C* p) { return p < end && (width < 0 || p - s < width); };
        if (type != 'c' && type != 'C' && type != '[' && type != 'n') while (s < end && blank(*s)) ++s;
        if (type == 'n') { if (store) { void* out = args.get<void*>(); const int64_t n = s - begin; std::memcpy(out, &n, size_t(bytes)); } continue; }
        if (s >= end) goto finished;
        switch (type) {
        case 'c': case 'C': case 's': case 'S': case '[': {
            uint8_t set[8192];
            bool inverse = false;
            if (type == '[') {
                std::memset(set, 0, sizeof set);
                if (*f == '^') { inverse = true; ++f; }
                const auto add = [&](uint32_t x) { set[x >> 3 & 8191] |= uint8_t(1 << (x & 7)); };
                if (*f == ']') { add(']'); ++f; }
                uint32_t last = 0;
                for (; *f && *f != ']'; ++f) {
                    const uint32_t x = kWide ? uint16_t(*f) : uint8_t(*f);
                    if (x != '-' || !last || f[1] == ']') { add(x); last = x; }
                    else {
                        uint32_t to = kWide ? uint16_t(*++f) : uint8_t(*++f), from = last;
                        if (from > to) std::swap(from, to);
                        for (; from <= to; ++from) add(from);
                        last = 0;
                    }
                }
                if (!*f) return done;
                ++f;
            }
            const bool upper = type == 'C' || type == 'S';
            const bool to_wide = upper ? (kWide ? wide : !narrow) : (kWide ? !narrow : wide);
            const bool character = type == 'c' || type == 'C';
            if (character && width < 0) width = 1;
            uint8_t* out = store ? args.get<uint8_t*>() : nullptr;
            const uint64_t size = store && safe ? args.get<uint32_t>() : ~0ull;
            if (store && safe && !size) { put_zero(out, to_wide); error() = ENOMEM_; return done; }
            const C* p = s;
            uint64_t n = 0;
            const auto put = [&](uint32_t x) { if (to_wide) { const char16_t w = char16_t(x); std::memcpy(out + 2 * n, &w, 2); } else out[n] = uint8_t(x); };
            for (; room(p); ++p) {
                const uint32_t x = kWide ? uint16_t(*p) : uint8_t(*p);
                if (!character && (type == '[' ? ((set[x >> 3] >> (x & 7) & 1) != 0) == inverse : blank(*p))) break;
                if (store) {
                    if (n >= size - (character ? 0 : 1)) { n = 0; put(0); error() = ENOMEM_; return done; }      // no room: the text is emptied
                    put(x);
                }
                ++n;
            }
            if (!n) return done;
            if (store && !character) put(0);
            s = p;
            if (store) ++done;
            tried = true;
            break;
        }
        case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': case 'p': {
            unsigned base = type == 'o' ? 8 : type == 'x' || type == 'X' || type == 'p' ? 16 : type == 'i' ? 0 : 10;
            if (type == 'p') bytes = 8;
            const C* p = s;
            bool negative = false, any = false;
            if (room(p) && (*p == '-' || *p == '+')) negative = *p++ == '-';
            if ((base == 0 || base == 16) && room(p) && *p == '0') {
                any = true;
                ++p;
                if (room(p) && (*p == 'x' || *p == 'X')) { ++p; base = 16; any = false; } else if (base == 0) base = 8;
            }
            if (base == 0) base = 10;
            uint64_t v = 0;
            for (; room(p); ++p) {
                const C x = *p;
                const unsigned d = x >= '0' && x <= '9' ? unsigned(x - '0') : x >= 'a' && x <= 'f' ? unsigned(x - 'a' + 10) : x >= 'A' && x <= 'F' ? unsigned(x - 'A' + 10) : 99;
                if (d >= base) break;
                v = v * base + d;
                any = true;
            }
            if (!any) { if (p >= end) { s = p; goto finished; } return done; }
            if (negative) v = 0 - v;
            if (store) { std::memcpy(args.get<void*>(), &v, size_t(bytes)); ++done; }
            s = p;
            tried = true;
            break;
        }
        case 'e': case 'E': case 'f': case 'g': case 'G': {
            const C* p = s;
            std::string text;
            bool any = false;
            if (room(p) && (*p == '-' || *p == '+')) text += char(*p++);
            const auto digits = [&] { bool some = false; for (; room(p) && *p >= '0' && *p <= '9'; ++p) { text += char(*p); some = true; } return some; };
            any = digits();
            if (room(p) && *p == '.') { text += '.'; ++p; any |= digits(); }
            if (!any) { if (p >= end) { s = p; goto finished; } return done; }
            if (room(p) && (*p == 'e' || *p == 'E')) {
                text += 'e'; ++p;
                if (room(p) && (*p == '-' || *p == '+')) text += char(*p++);
                digits();
            }
            const double v = parse_double<char>(text.c_str(), nullptr);
            if (store) {
                void* out = args.get<void*>();
                if (real == 8) std::memcpy(out, &v, 8); else { const float x = float(v); std::memcpy(out, &x, 4); }
                ++done;
            }
            s = p;
            tried = true;
            break;
        }
        default: return done;
        }
    }
    return done;
finished:                                                       // the text ended too soon
    return done || tried ? done : -1;
}

template <class C> int sscanf_(X64Context& c, const C* s, const C* f) { return scan(c, s, ~0ull, f, VarArgs(c, 2), false); }
template <class C> int sscanf_s_(X64Context& c, const C* s, const C* f) { return scan(c, s, ~0ull, f, VarArgs(c, 2), true); }
template <class C> int snscanf_(X64Context& c, const C* s, uint64_t n, const C* f) { return scan(c, s, n, f, VarArgs(c, 3), false); }
template <class C> int snscanf_s_(X64Context& c, const C* s, uint64_t n, const C* f) { return scan(c, s, n, f, VarArgs(c, 3), true); }

const Export kExports[] = {
    NUE_CRT_AS("sscanf", sscanf_<char>, Done, ""), NUE_CRT_AS("swscanf", sscanf_<char16_t>, Done, ""), NUE_CRT_AS("sscanf_s", sscanf_s_<char>, Done, ""), NUE_CRT_AS("swscanf_s", sscanf_s_<char16_t>, Done, ""),
    NUE_CRT_AS("_snscanf", snscanf_<char>, Done, ""), NUE_CRT_AS("_snwscanf", snscanf_<char16_t>, Done, ""), NUE_CRT_AS("_snscanf_s", snscanf_s_<char>, Done, ""), NUE_CRT_AS("_snwscanf_s", snscanf_s_<char16_t>, Done, ""),
};
}  // namespace
void add_scan() { add_library(kLibrary, kExports, std::size(kExports)); }

}  // namespace nue::legacy::xone::crt
